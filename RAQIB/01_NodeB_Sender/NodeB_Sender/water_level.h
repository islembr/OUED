#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>

namespace water {
// HC-SR04 nominal limits. Narrow these to the verified installation envelope.
struct Config {
  float minCm = 2.0f, maxCm = 400.0f;
  uint32_t intervalMs = 65, staleMs = 3000;
  float clusterCm = 3.0f;
};
enum Status : uint8_t {
  Disabled = 0, NoEcho = 1, Empty = 2, Water = 3,
  Uncalibrated = 4, OutOfRange = 5, Unreliable = 6
};
inline const char* name(uint8_t s) {
  switch (s) {
    case Disabled: return "DISABLED";
    case NoEcho: return "NO ECHO";
    case Empty: return "VALID EMPTY";
    case Water: return "VALID WATER";
    case Uncalibrated: return "UNCALIBRATED";
    case OutOfRange: return "OUT OF RANGE";
    default: return "SAMPLES UNRELIABLE";
  }
}
inline bool heightValid(float h, const Config& c = Config()) {
  return isfinite(h) && h >= c.minCm && h <= c.maxCm;
}
// Single atomic Preferences blob, independent of the untrusted legacy usbase.
struct Calibration { uint32_t schema; float height; uint32_t check; };
inline Calibration calibration(float h) {
  Calibration r = {0x55530101UL, h, 0};
  uint32_t bits; memcpy(&bits, &h, sizeof(bits));
  r.check = bits ^ r.schema ^ 0xA61C93E5UL;
  return r;
}
inline bool confirmed(const Calibration& r, const Config& c = Config()) {
  return r.schema == 0x55530101UL && heightValid(r.height, c) &&
         r.check == calibration(r.height).check;
}
struct Reading {
  Status status = Uncalibrated;
  bool valid = false;
  float rawCm = -1, filteredCm = -1, depthCm = -1;
  uint32_t echoUs = 0;
  uint32_t historyAgeMs = 0;
};
class Acquisition {
 public:
  explicit Acquisition(Config c = Config()) : cfg(c) {}
  Config cfg;
  Reading reading;
  bool calibrated() const { return heightValid(height, cfg); }
  float mountingHeight() const { return height; }
  bool setHeight(float h) {
    if (!heightValid(h, cfg)) return false;
    height = h; reset(); return true;
  }
  void clearHeight() { height = -1; reset(); }
  void reset() { count = 0; haveSample = false; reading = Reading(); invalidate(Unreliable); }
  void disable() { reset(); reading.status = Disabled; }
  bool due(uint32_t now) const {
    return !triggered || uint32_t(now - lastTrigger) >= cfg.intervalMs;
  }
  void triggeredAt(uint32_t now) { triggered = true; lastTrigger = now; }
  void expire(uint32_t now) {
    if (haveSample && uint32_t(now - lastSample) > cfg.staleMs) {
      reset(); haveSample = false;
    }
  }
  Reading sample(uint32_t echo, uint32_t now) {
    expire(now);
    lastSample = now; haveSample = true;
    reading.echoUs = echo;
    reading.rawCm = echo ? echo / 58.2f : -1;
    if (!echo) { count = 0; invalidate(NoEcho); return reading; }
    if (!isfinite(reading.rawCm) || reading.rawCm < cfg.minCm || reading.rawCm > cfg.maxCm) {
      count = 0; invalidate(OutOfRange); return reading;
    }
    if (count < 3) { times[count] = now; values[count++] = reading.rawCm; }
    else { values[0] = values[1]; values[1] = values[2]; values[2] = reading.rawCm;
      times[0] = times[1]; times[1] = times[2]; times[2] = now; }
    invalidate(Unreliable);
    if (count < 3) return reading;
    reading.historyAgeMs = uint32_t(now - times[0]);
    float sorted[3] = {values[0], values[1], values[2]};
    for (int i = 0; i < 2; ++i) for (int j = i + 1; j < 3; ++j)
      if (sorted[j] < sorted[i]) { float t = sorted[i]; sorted[i] = sorted[j]; sorted[j] = t; }
    float a = values[1] - values[0], b = values[2] - values[1];
    float small = fminf(fabsf(a), fabsf(b)), large = fmaxf(fabsf(a), fabsf(b));
    // Three agreeing echoes OR two sustained, similarly sized steps. A single
    // jump is pending/unreliable; a real step is accepted after three new echoes.
    bool trend = a * b > 0 && small >= 0.5f && small >= large * 0.25f;
    if (sorted[2] - sorted[0] > cfg.clusterCm && !trend) return reading;
    if (!calibrated()) return reading;
    reading.filteredCm = sorted[1];
    reading.depthCm = fmaxf(0, height - reading.filteredCm);
    reading.valid = true;
    reading.status = reading.depthCm > 0 ? Water : Empty;
    return reading;
  }
 private:
  float height = -1, values[3] = {};
  uint8_t count = 0;
  uint32_t times[3]{};
  uint32_t lastTrigger = 0, lastSample = 0;
  bool triggered = false, haveSample = false;
  void invalidate(Status s) {
    reading.valid = false; reading.depthCm = reading.filteredCm = -1;
    reading.status = calibrated() ? s : Uncalibrated;
  }
};
} // namespace water
