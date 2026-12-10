#pragma once
#include <stdint.h>
#include <limits.h>
#include "water_level.h"
#include "analog_sensor.h"
#include "acoustic.h"

namespace acquisition {
constexpr uint32_t waterPeriodMs = 100, rainPeriodMs = 100, soilPeriodMs = 250;
constexpr uint32_t oledPeriodMs = 500, diagnosticsPeriodMs = 5000;
constexpr uint32_t waterStaleMs = 1000, analogStaleMs = 1500, soundStaleMs = 1000;

class Schedule {
 public:
  explicit Schedule(uint32_t period) : period_(period) {}
  bool take(uint32_t now) {
    if (!started_) { started_ = true; last_ = now; return true; }
    const uint32_t elapsed = now - last_;
    if (elapsed < period_) return false;
    const uint32_t slots = elapsed / period_;
    missed += slots - 1;
    const uint32_t late = elapsed - period_;
    if (late > maximumDelayMs) maximumDelayMs = late;
    last_ += slots * period_;
    return true;
  }
  uint32_t missed = 0, maximumDelayMs = 0;
 private:
  uint32_t period_, last_ = 0;
  bool started_ = false;
};

struct Timing {
  uint64_t lastStartUs = 0, maxIntervalUs = 0, maxDurationUs = 0;
  uint32_t calls = 0;
  void record(uint64_t start, uint64_t end) {
    if (calls && start >= lastStartUs && start - lastStartUs > maxIntervalUs)
      maxIntervalUs = start - lastStartUs;
    if (end >= start && end - start > maxDurationUs) maxDurationUs = end - start;
    lastStartUs = start;
    ++calls;
  }
};

struct Stamp {
  Stamp() = default;
  Stamp(bool acquired, uint64_t time, uint64_t age) : sampled(acquired), sourceMs(time), ageMs(age) {}
  bool sampled = false;
  uint64_t sourceMs = 0, ageMs = UINT64_MAX;
  void refresh(uint64_t now) {
    ageMs = sampled && now >= sourceMs ? now - sourceMs : UINT64_MAX;
  }
};

struct Snapshot {
  uint64_t createdMs = 0;
  uint32_t sequence = 0;
  char boot[17]{};
  water::Reading water;
  analog_sensor::Reading rain, soil;
  acoustic::Reading sound;
  Stamp waterTime, rainTime, soilTime, soundTime;
  bool waterConfirmed = false, rainConfirmed = false, soilConfirmed = false, soundConfirmed = false;
  float mountingHeight = -1;
  analog_sensor::Calibration rainCalibration{}, soilCalibration{};
  int16_t noiseFloor10 = 0;

  void age(uint64_t now) {
    createdMs = now;
    waterTime.refresh(now); rainTime.refresh(now); soilTime.refresh(now); soundTime.refresh(now);
    if (waterTime.ageMs > waterStaleMs && water.valid) {
      water.valid = false; water.depthCm = -1; water.status = water::Unreliable;
    }
    invalidateAnalog(rain, rainTime);
    invalidateAnalog(soil, soilTime);
    if (soundTime.ageMs > soundStaleMs && sound.valid()) sound.quality = acoustic::Quality::Stale;
  }
 private:
  static void invalidateAnalog(analog_sensor::Reading& reading, const Stamp& time) {
    if (time.ageMs > analogStaleMs && reading.valid()) {
      reading.quality = analog_sensor::Quality::Stale;
      reading.percent = analog_sensor::unavailable;
    }
  }
};
} // namespace acquisition
