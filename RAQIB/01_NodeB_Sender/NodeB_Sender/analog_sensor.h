#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace analog_sensor {
constexpr unsigned adcMax = 4095;
constexpr unsigned railGuard = 8;
constexpr unsigned minimumSpan = 128;
constexpr uint16_t unavailable = UINT16_MAX;

enum class Polarity : uint8_t { Falling, Rising };
struct Calibration {
  uint16_t dry, wet;
  Polarity polarity;
  bool confirmed;
};

inline bool validCalibration(Calibration c) {
  if (c.dry <= railGuard || c.wet <= railGuard ||
      c.dry >= adcMax - railGuard || c.wet >= adcMax - railGuard) return false;
  const int span = int(c.wet) - int(c.dry);
  return (c.polarity == Polarity::Falling && span <= -int(minimumSpan)) ||
         (c.polarity == Polarity::Rising && span >= int(minimumSpan));
}

inline bool parseEndpoint(const char* text, uint16_t& endpoint) {
  if (!text || !*text) return false;
  unsigned value = 0;
  for (; *text; ++text) {
    if (*text < '0' || *text > '9') return false;
    value = value * 10 + unsigned(*text - '0');
    if (value > adcMax) return false;
  }
  endpoint = uint16_t(value);
  return true;
}

struct Record {
  uint32_t schema;
  uint16_t dry, wet;
  uint8_t polarity, confirmed;
  uint16_t reserved;
  uint32_t check;
};
static_assert(sizeof(Record) == 16, "Unexpected analog calibration record layout");
constexpr uint32_t schema = 0x41444331u;

inline uint32_t checksum(const Record& r) {
  uint32_t hash = 2166136261u;
  const auto* bytes = reinterpret_cast<const unsigned char*>(&r);
  for (size_t i = 0; i < offsetof(Record, check); ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}

inline Record makeRecord(Calibration c) {
  Record r{schema, c.dry, c.wet, uint8_t(c.polarity), uint8_t(c.confirmed), 0, 0};
  r.check = checksum(r);
  return r;
}

inline bool decodeRecord(const Record& r, Calibration& result) {
  if (r.schema != schema || r.confirmed > 1 || r.reserved != 0 || r.check != checksum(r)) return false;
  Calibration candidate{r.dry, r.wet, Polarity(r.polarity), r.confirmed == 1};
  if (!validCalibration(candidate)) return false;
  result = candidate;
  return true;
}

// The store is an opened Preferences namespace (or its host test substitute).
template <typename Store>
bool restore(Store& store, const char* key, Calibration& config) {
  if (!store.isKey(key)) return true;
  Record record{};
  return store.getBytesLength(key) == sizeof(record) &&
         store.getBytes(key, &record, sizeof(record)) == sizeof(record) && decodeRecord(record, config);
}

template <typename Store>
bool persist(Store& store, const char* key, Calibration config) {
  if (!validCalibration(config)) return false;
  const Record record = makeRecord(config);
  Record verify{};
  return store.putBytes(key, &record, sizeof(record)) == sizeof(record) &&
         store.getBytesLength(key) == sizeof(verify) &&
         store.getBytes(key, &verify, sizeof(verify)) == sizeof(verify) &&
         memcmp(&record, &verify, sizeof(record)) == 0;
}

struct PendingCalibration {
  Calibration value{};
  uint32_t since = 0;
  bool armed = false;
  bool stage(Calibration next, uint32_t now) {
    armed = validCalibration(next);
    if (armed) { value = next; since = now; }
    return armed;
  }
  bool take(uint32_t now, Calibration& result) {
    const bool valid = armed && uint32_t(now - since) <= 60000;
    armed = false;
    if (valid) result = value;
    return valid;
  }
};

enum class Quality : uint8_t { Warming, Valid, InvalidCalibration, Stale, AdcError, LowRail, HighRail, Unstable };
inline const char* qualityName(Quality q) {
  switch (q) {
    case Quality::Warming: return "WARMING";
    case Quality::Valid: return "VALID";
    case Quality::InvalidCalibration: return "INVALID_CALIBRATION";
    case Quality::Stale: return "STALE";
    case Quality::AdcError: return "ADC_ERROR";
    case Quality::LowRail: return "LOW_RAIL";
    case Quality::HighRail: return "HIGH_RAIL";
    case Quality::Unstable: return "UNSTABLE";
  }
  return "UNKNOWN";
}

struct Reading {
  uint16_t raw = unavailable;
  uint16_t filtered = unavailable;
  uint16_t percent = unavailable;
  uint32_t sampledAt = 0;
  uint32_t historyAgeMs = 0;
  Quality quality = Quality::Warming;
  bool valid() const { return quality == Quality::Valid; }
};

// Choose an odd window and require a majority near the median. The default
// accepts a coherent step on the third new sample and rejects single spikes.
template <unsigned Window = 5>
class Channel {
  static_assert(Window >= 3 && Window <= 15 && Window % 2 == 1, "Use an odd ADC window from 3 to 15");
 public:
  Channel(uint32_t staleMs = 1000, uint16_t agreementCounts = 500)
    : staleMs_(staleMs), agreementCounts_(agreementCounts) {}

  void configure(Calibration c, bool storageOk = true) {
    calibration_ = c;
    calibrationOk_ = storageOk && validCalibration(c);
    count_ = next_ = 0;
    sampled_ = false;
    current_ = Reading{};
  }

  Calibration calibration() const { return calibration_; }

  Reading reading(uint32_t now) const {
    Reading result = current_;
    if (!calibrationOk_) result.quality = Quality::InvalidCalibration;
    else if (sampled_ && uint32_t(now - current_.sampledAt) > staleMs_) result.quality = Quality::Stale;
    if (!result.valid()) result.percent = unavailable;
    return result;
  }

  void sample(int code, uint32_t now) {
    if (sampled_ && uint32_t(now - current_.sampledAt) > staleMs_) count_ = next_ = 0;
    sampled_ = true;
    current_ = Reading{};
    current_.sampledAt = now;
    if (code < 0 || code > int(adcMax)) {
      count_ = next_ = 0;
      current_.quality = Quality::AdcError;
      return;
    }
    current_.raw = uint16_t(code);
    window_[next_] = uint16_t(code);
    times_[next_] = now;
    next_ = (next_ + 1) % Window;
    if (count_ < Window) ++count_;
    if (count_ != Window) return;
    current_.historyAgeMs = uint32_t(now - times_[next_]);

    uint16_t sorted[Window];
    memcpy(sorted, window_, sizeof(sorted));
    for (unsigned i = 1; i < Window; ++i) {
      const auto value = sorted[i];
      unsigned j = i;
      while (j && sorted[j - 1] > value) { sorted[j] = sorted[j - 1]; --j; }
      sorted[j] = value;
    }
    const uint16_t median = sorted[Window / 2];
    current_.filtered = median;
    if (median <= railGuard || median >= adcMax - railGuard) {
      current_.quality = median <= railGuard ? Quality::LowRail : Quality::HighRail;
      return;
    }
    unsigned agreement = 0;
    for (auto value : sorted) {
      const unsigned difference = value > median ? value - median : median - value;
      if (value > railGuard && value < adcMax - railGuard && difference <= agreementCounts_) ++agreement;
    }
    if (agreement <= Window / 2) { current_.quality = Quality::Unstable; return; }
    if (!calibrationOk_) return;

    const bool rising = calibration_.polarity == Polarity::Rising;
    const int span = rising ? calibration_.wet - calibration_.dry : calibration_.dry - calibration_.wet;
    const int wetness = rising ? median - calibration_.dry : calibration_.dry - median;
    current_.percent = wetness <= 0 ? 0 : wetness >= span ? 100 : uint16_t((wetness * 100 + span / 2) / span);
    current_.quality = Quality::Valid;
  }

 private:
  uint32_t staleMs_;
  uint16_t agreementCounts_;
  Calibration calibration_{};
  bool calibrationOk_ = false, sampled_ = false;
  Reading current_{};
  uint16_t window_[Window]{};
  uint32_t times_[Window]{};
  unsigned count_ = 0, next_ = 0;
};
} // namespace analog_sensor
