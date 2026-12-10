#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "acquisition_state.h"

namespace markaz_link {
enum class Unit : uint8_t { Unknown, Adc, Percent, DepthCm, DistanceCm, Dbfs, Index };
enum class Mode : uint8_t { Unconfigured, Secure, Markaz };
enum class Band : uint8_t { Unconfirmed, Low433, High868 };

struct Profile {
  bool receiverEnabled = false;
  uint32_t frequencyHz = 0, bandwidthHz = 125000;
  uint8_t sf = 7, cr = 5, sync = 0x12;
  uint16_t preamble = 8;
  bool crc = true, invertIq = false, explicitHeader = true;
  int8_t txDbm = 5;
  Unit soil = Unit::Unknown, rain = Unit::Unknown, water = Unit::Unknown, sound = Unit::Unknown;
  double datum = NAN, distanceMin = 2, distanceMax = 400;
  double quiet = NAN, strong = NAN;
  uint32_t staleMs = 90000, intervalMs = 30000, jitterMs = 250;
  double airtimePercent = 1.0;
  uint32_t fingerprint = 0;
};

inline bool analogUnit(Unit u) { return u == Unit::Adc || u == Unit::Percent; }
inline bool compatible(const Profile& p) {
  return p.receiverEnabled && p.frequencyHz >= 863000000 && p.frequencyHz <= 928000000 &&
    (p.bandwidthHz == 125000 || p.bandwidthHz == 250000 || p.bandwidthHz == 500000) &&
    p.sf >= 5 && p.sf <= 12 && p.cr >= 5 && p.cr <= 8 && p.preamble >= 6 &&
    p.explicitHeader && p.txDbm >= -9 && p.txDbm <= 14 && analogUnit(p.soil) && analogUnit(p.rain) &&
    (p.water == Unit::DepthCm || (p.water == Unit::DistanceCm && isfinite(p.datum) && p.datum > 0 &&
      p.datum <= 400 && p.distanceMin >= 2 && p.distanceMax <= 400 && p.distanceMax > p.distanceMin)) &&
    (p.sound == Unit::Dbfs || (p.sound == Unit::Index && isfinite(p.quiet) && isfinite(p.strong) &&
      p.quiet >= -120 && p.strong <= 0 && p.quiet < p.strong)) &&
    p.intervalMs >= 1000 && p.intervalMs <= 60000 && p.staleMs >= 5000 && p.staleMs <= 180000 &&
    (uint64_t(p.intervalMs) + p.jitterMs) * 3 + 6500 < p.staleMs &&
    p.jitterMs <= 1000 && p.airtimePercent >= .1 && p.airtimePercent <= 1 && p.fingerprint != 0;
}

inline bool allowed(Mode mode, Band band, const Profile& p) {
  return (mode == Mode::Secure && band == Band::Low433) ||
         (mode == Mode::Markaz && band == Band::High868 && compatible(p));
}

struct Selection {
  uint32_t version = 0x4c4b0001, fingerprint = 0;
  Mode mode = Mode::Unconfigured;
  Band band = Band::Unconfirmed;
  uint16_t reserved = 0;
  uint32_t check = 0;
};
inline uint32_t selectionCheck(const Selection& s) {
  return s.version ^ s.fingerprint ^ uint32_t(s.mode) ^ (uint32_t(s.band) << 8) ^ 0x865a3b71;
}
inline bool validSelection(const Selection& s, const Profile& p) {
  return s.version == 0x4c4b0001 && !s.reserved && s.check == selectionCheck(s) &&
    allowed(s.mode, s.band, p) && s.fingerprint == (s.mode == Mode::Markaz ? p.fingerprint : 0);
}

// Buffer writer reports overflow, never transmits a truncated object.
class Writer {
 public:
  Writer(char* data, size_t capacity) : data_(data), capacity_(capacity) { if (capacity_) data_[0] = 0; }
  void text(const char* value) {
    const size_t n = strlen(value);
    if (!ok_ || size_ + n >= capacity_) { ok_ = false; return; }
    memcpy(data_ + size_, value, n + 1); size_ += n;
  }
  void number(double value) {
    if (!isfinite(value)) { text("null"); return; }
    char valueText[32];
    const int n = snprintf(valueText, sizeof(valueText), "%.3f", value == 0 ? 0.0 : value);
    if (n < 0 || size_t(n) >= sizeof(valueText)) { ok_ = false; return; }
    size_t length = size_t(n);
    while (length && valueText[length - 1] == '0') valueText[--length] = 0;
    if (length && valueText[length - 1] == '.') valueText[--length] = 0;
    if (!strcmp(valueText, "-0")) strcpy(valueText, "0");
    text(valueText);
  }
  void integer(uint64_t value) {
    char valueText[32]; snprintf(valueText, sizeof(valueText), "%llu", (unsigned long long)value); text(valueText);
  }
  size_t size() const { return ok_ && size_ <= 255 ? size_ : 0; }
 private:
  char* data_; size_t capacity_, size_ = 0; bool ok_ = true;
};

struct Identity {
  char boot[17]{};
  uint32_t nextSequence = 1;
  uint64_t lastSample = 0;
  bool sent = false, exhausted = false;
  void reset(const char* id) {
    *this = Identity{};
    if (id) strncpy(boot, id, sizeof(boot) - 1);
  }
  bool usable() const {
    const auto n = strlen(boot);
    if (!n || n > 16 || exhausted) return false;
    for (const char* c = boot; *c; ++c) if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
      (*c >= '0' && *c <= '9') || *c == '_' || *c == '-')) return false;
    return true;
  }
  void attempted(uint64_t source) {
    lastSample = source; sent = true;
    if (nextSequence == UINT32_MAX) exhausted = true;
    else ++nextSequence;
  }
};

struct Packet { char data[256]{}; size_t size = 0; uint64_t sourceMs = 0; };

inline uint64_t sourceTime(const acquisition::Stamp& stamp, uint32_t filterLagMs) {
  return stamp.sampled && stamp.sourceMs >= filterLagMs ? stamp.sourceMs - filterLagMs : 0;
}

inline double analogValue(const analog_sensor::Reading& reading, bool confirmed, Unit unit) {
  if (!reading.valid() || reading.filtered > 4095) return NAN;
  if (unit == Unit::Adc) return reading.filtered;
  return unit == Unit::Percent && confirmed && reading.percent <= 100 ? reading.percent : NAN;
}

inline bool serialize(const acquisition::Snapshot& input, const Profile& p, const Identity& id,
                      uint64_t now, Packet& out, uint32_t transitMs = 0) {
  out = Packet{};
  if (!compatible(p) || !id.usable() || now > 9007199254740991ULL) return false;
  auto snapshot = input;
  snapshot.age(now + transitMs);
  double soil = analogValue(snapshot.soil, snapshot.soilConfirmed, p.soil);
  double rain = analogValue(snapshot.rain, snapshot.rainConfirmed, p.rain);
  double water = NAN, sound = NAN;
  if (snapshot.water.valid && snapshot.waterConfirmed) {
    if (p.water == Unit::DepthCm) water = snapshot.water.depthCm;
    else if (fabs(p.datum - snapshot.mountingHeight) <= .01 &&
      snapshot.water.filteredCm >= p.distanceMin && snapshot.water.filteredCm <= p.distanceMax &&
      snapshot.water.filteredCm <= p.datum) water = snapshot.water.filteredCm;
  }
  if (!isfinite(water) || water < 0 || water > 400) water = NAN;
  if (snapshot.sound.valid() && isfinite(snapshot.sound.dbfs) && snapshot.sound.dbfs >= -120 &&
      snapshot.sound.dbfs <= 0 && snapshot.sound.rms > 0) {
    sound = snapshot.sound.dbfs;
    if (p.sound == Unit::Index) sound = fmax(0.0, fmin(100.0, 100 * (sound - p.quiet) / (p.strong - p.quiet)));
  }
  // Conservative source clock includes the oldest contributing point in each
  // fixed window. This avoids turning filter history into apparently new data.
  uint64_t source = now;
  bool contributes = false;
  auto include = [&](double value, const acquisition::Stamp& stamp, uint32_t lag) {
    if (!isfinite(value)) return;
    const auto time = sourceTime(stamp, lag);
    if (time < source) source = time;
    contributes = true;
  };
  include(water, snapshot.waterTime, snapshot.water.historyAgeMs);
  include(rain, snapshot.rainTime, snapshot.rain.historyAgeMs);
  include(soil, snapshot.soilTime, snapshot.soil.historyAgeMs);
  include(sound, snapshot.soundTime, 560); // 500ms window plus <=60ms DMA queue.
  if (!contributes) source = now; // A fresh, explicitly all-null fault report.
  if (source > now || now - source + transitMs > p.staleMs || (id.sent && source <= id.lastSample)) return false;
  Writer w(out.data, sizeof(out.data));
  w.text("{\"humidity\":"); w.number(soil);
  w.text(",\"raindrop\":"); w.number(rain);
  w.text(",\"water_level\":"); w.number(water);
  w.text(",\"rain_sound\":"); w.number(sound);
  w.text(",\"boot\":\""); w.text(id.boot); w.text("\",\"seq\":"); w.integer(id.nextSequence);
  w.text(",\"ms\":"); w.integer(source);
  w.text(",\"age_ms\":"); w.integer(now - source + transitMs); w.text("}");
  out.size = w.size(); out.sourceMs = source;
  return out.size != 0;
}

class AirtimeGate {
 public:
  uint64_t nextMs = 0;
  uint32_t errors = 0, attempted = 0;
  bool due(uint64_t now) const { return now >= nextMs; }
  bool budget(const Profile& p, uint32_t airMs) const {
    return uint64_t(ceil(airMs * 100.0 / p.airtimePercent)) + 20 <= p.intervalMs;
  }
  void reserve(uint64_t now, const Profile& p, uint32_t airMs, uint32_t random) {
    const uint64_t quiet = uint64_t(ceil(airMs * 100.0 / p.airtimePercent)) + 20;
    const uint64_t interval = quiet > p.intervalMs ? quiet : p.intervalMs;
    nextMs = now + interval + (p.jitterMs ? random % (p.jitterMs + 1) : 0);
    ++attempted;
  }
};
} // namespace markaz_link
