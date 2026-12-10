#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>

namespace acoustic {
constexpr uint32_t sampleRate = 16000;
constexpr unsigned blockSamples = 160;
constexpr unsigned maxWindowSamples = sampleRate / 2;
constexpr int32_t fullScale = 8388608;
constexpr uint64_t staleMs = 750;
constexpr double dbFloor = -120.0;
constexpr int16_t invalidDb10 = INT16_MIN;
constexpr uint16_t invalidPeak = UINT16_MAX;

inline int32_t decode(uint32_t word) {
  const uint32_t code = word >> 8;
  return code >= uint32_t(fullScale) ? int32_t(code) - 2 * fullScale : int32_t(code);
}

enum class Quality : uint8_t {
  Collecting, InitError, ReadError, Incomplete, Overrun, Stale, Clipped, ConstantSignal, Low, Valid
};
inline const char* name(Quality quality) {
  switch (quality) {
    case Quality::Collecting: return "COLLECTING";
    case Quality::InitError: return "INIT_ERROR";
    case Quality::ReadError: return "READ_ERROR";
    case Quality::Incomplete: return "INCOMPLETE";
    case Quality::Overrun: return "OVERRUN";
    case Quality::Stale: return "STALE";
    case Quality::Clipped: return "CLIPPED";
    case Quality::ConstantSignal: return "CONSTANT_SIGNAL";
    case Quality::Low: return "LOW";
    case Quality::Valid: return "VALID";
  }
  return "UNKNOWN";
}

struct Reading {
  Quality quality = Quality::Collecting;
  uint64_t completedMs = 0;
  unsigned samples = 0, clipped = 0;
  int32_t minimum = 0, maximum = 0;
  double dc = 0, rms = 0, peak = 0, dbfs = dbFloor;
  bool valid() const { return quality == Quality::Valid || quality == Quality::Low; }
};

class Processor {
 public:
  explicit Processor(unsigned samples) : target_(samples) {}

  void fault(Quality quality) {
    latest_ = Reading{};
    latest_.quality = quality;
    latest_.samples = count_;
    constantRun_ = 0;
    clearWindow();
  }

  // Returns true when a complete window was published.
  bool push(uint32_t word, uint64_t now) {
    if (target_ == 0 || target_ > maxWindowSamples) {
      fault(Quality::InitError);
      return false;
    }
    const int32_t sample = decode(word);
    if (!count_ || sample < minimum_) minimum_ = sample;
    if (!count_ || sample > maximum_) maximum_ = sample;
    if (sample == -fullScale || sample == fullScale - 1) ++clipped_;
    sum_ += sample;
    squares_ += int64_t(sample) * sample;
    if (++count_ < target_) return false;

    const int64_t center = sum_ / count_;
    const int64_t residual = sum_ - center * count_;
    // Compute the integer-centered sum first. This preserves small signals
    // riding on a large DC offset and keeps all integer terms within int64_t.
    const int64_t centered = squares_ - center * (2 * sum_ - center * count_);
    const double variance = (double(centered) - double(residual * residual) / count_) / count_;
    latest_.samples = count_;
    latest_.clipped = clipped_;
    latest_.minimum = minimum_;
    latest_.maximum = maximum_;
    latest_.dc = double(sum_) / count_;
    latest_.rms = sqrt(fmax(0.0, variance)) / fullScale;
    latest_.peak = fmax(maximum_ - latest_.dc, latest_.dc - minimum_) / fullScale;
    const double db = latest_.rms > 0 ? 20.0 * log10(latest_.rms) : dbFloor;
    latest_.dbfs = fmax(dbFloor, fmin(0.0, db));
    if (minimum_ == maximum_ && minimum_ != 0) {
      if (constantCode_ != minimum_) constantRun_ = 0;
      constantCode_ = minimum_;
      if (constantRun_ < 3) ++constantRun_;
    } else {
      constantRun_ = 0;
    }
    latest_.quality = clipped_ ? Quality::Clipped : constantRun_ >= 3 ? Quality::ConstantSignal
                       : latest_.dbfs <= -90 ? Quality::Low : Quality::Valid;
    latest_.completedMs = now;
    clearWindow();
    return true;
  }

  Reading reading(uint64_t now) const {
    Reading result = latest_;
    if (result.valid() && now >= result.completedMs && now - result.completedMs > staleMs)
      result.quality = Quality::Stale;
    return result;
  }

 private:
  void clearWindow() { count_ = clipped_ = 0; sum_ = squares_ = 0; }
  unsigned target_, count_ = 0, clipped_ = 0, constantRun_ = 0;
  int32_t minimum_ = 0, maximum_ = 0, constantCode_ = 0;
  int64_t sum_ = 0, squares_ = 0;
  Reading latest_{};
};

inline Quality readQuality(bool success, size_t bytes, size_t expected, bool overrun) {
  if (overrun) return Quality::Overrun;
  if (bytes && bytes != expected) return Quality::Incomplete;
  if (!success || !bytes) return Quality::ReadError;
  return Quality::Valid;
}

inline int16_t db10(const Reading& r) { return r.valid() ? int16_t(lround(r.dbfs * 10)) : invalidDb10; }
inline uint16_t peakPercent(const Reading& r) {
  return r.valid() ? uint16_t(lround(fmin(1.0, r.peak) * 100)) : invalidPeak;
}

constexpr int16_t minFloor10 = -1000, maxFloor10 = -200;
constexpr uint32_t floorTag = 0x4d490000;
inline uint32_t encodeFloor(int16_t level) { return floorTag | uint16_t(-int32_t(level)); }
inline bool decodeFloor(uint32_t record, int16_t& level) {
  const int32_t candidate = -int32_t(record & 0xffff);
  if ((record & 0xffff0000) != floorTag || candidate < minFloor10 || candidate > maxFloor10)
    return false;
  level = int16_t(candidate);
  return true;
}
template <typename Store>
bool restoreFloor(Store& store, const char* key, int16_t& level) {
  return decodeFloor(store.getUInt(key, 0), level);
}
template <typename Store>
bool saveFloor(Store& store, const char* key, int16_t level) {
  const uint32_t record = encodeFloor(level);
  int16_t checked = 0;
  return decodeFloor(record, checked) && store.putUInt(key, record) == sizeof(record)
         && store.getUInt(key, 0) == record;
}

class FloorCapture {
 public:
  enum class State : uint8_t { Idle, Collecting, Rejected, Ready, Reset };
  void start(uint64_t now) { *this = FloorCapture{}; state = State::Collecting; since = now; }
  void reset(uint64_t now) { *this = FloorCapture{}; state = State::Reset; since = now; }
  void expire(uint64_t now) {
    if (now < since) return;
    if (state == State::Collecting && now - since > 10000) state = State::Rejected;
    if ((state == State::Ready || state == State::Reset) && now - since > 60000) state = State::Idle;
  }
  void observe(const Reading& r, uint64_t now) {
    if (now < since) return;
    expire(now);
    if (state != State::Collecting) return;
    const int16_t value = db10(r);
    if (value < minFloor10 || value > maxFloor10) { state = State::Rejected; return; }
    if (skipFirst_) { skipFirst_ = false; return; } // Window could have started before the command.
    if (!count_ || value < low_) low_ = value;
    if (!count_ || value > high_) high_ = value;
    if (high_ - low_ > 60) { state = State::Rejected; return; }
    sum_ += value;
    if (++count_ == 8) {
      level = int16_t(lround(double(sum_) / count_));
      since = now;
      state = State::Ready;
    }
  }
  State state = State::Idle;
  int16_t level = 0;
 private:
  uint64_t since = 0;
  bool skipFirst_ = true;
  unsigned count_ = 0;
  int16_t low_ = 0, high_ = 0;
  int32_t sum_ = 0;
};
} // namespace acoustic
