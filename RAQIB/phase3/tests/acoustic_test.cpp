#include "acoustic.h"
#include <assert.h>
#include <initializer_list>
#include <stdio.h>

using namespace acoustic;

static uint32_t pack(int32_t code, uint8_t padding = 0) {
  return (uint32_t(code) << 8) | padding;
}

static void near(double value, double expected, double tolerance) {
  assert(fabs(value - expected) < tolerance);
}

struct Store {
  uint32_t value = 0;
  bool fail = false;
  uint32_t getUInt(const char*, uint32_t fallback) { return value ? value : fallback; }
  size_t putUInt(const char*, uint32_t record) {
    if (fail) return 0;
    value = record;
    return sizeof(value);
  }
};

static void signalTests(unsigned count) {
  Processor p(count);
  for (unsigned i = 0; i < count; ++i)
    assert(p.push(pack(0, 0xff), 250) == (i + 1 == count));
  auto r = p.reading(250);
  assert(r.quality == Quality::Low && r.dbfs == -120 && r.peak == 0 && r.rms == 0);
  assert(db10(r) == -1200 && peakPercent(r) == 0);
  assert(p.reading(1000).valid() && p.reading(1001).quality == Quality::Stale);

  for (unsigned i = 0; i < count; ++i) {
    const auto tone = int32_t(lround((fullScale / 2) * sin(i % 16 * 0.392699081698724)));
    p.push(pack(1538921 + tone), 500);
  }
  r = p.reading(500);
  near(r.dc, 1538921, 0.01);
  near(r.rms, 0.5 / sqrt(2.0), 1e-7);
  near(r.peak, 0.5, 1e-7);
  near(r.dbfs, -9.03089987, 1e-5);
  assert(db10(r) == -90 && peakPercent(r) == 50);

  // Resolve a one-count signal near the positive rail without cancellation.
  for (unsigned i = 0; i < count; ++i)
    p.push(pack(fullScale - 100 + (i % 2 ? 1 : -1)), 700);
  r = p.reading(700);
  near(r.rms * fullScale, 1.0, 1e-12);
  assert(r.quality == Quality::Low && r.dbfs == dbFloor);
  for (unsigned i = 0; i < count; ++i)
    p.push(pack(i % 2 ? fullScale - 1 : -fullScale), 950);
  r = p.reading(950);
  assert(r.quality == Quality::Clipped && r.clipped == count);
  assert(r.minimum == -fullScale && r.maximum == fullScale - 1);
  near(r.rms, 1.0, 1e-6);
  assert(db10(r) == invalidDb10 && peakPercent(r) == invalidPeak);

  for (unsigned cycle = 0; cycle < 3; ++cycle)
    for (unsigned i = 0; i < count; ++i) p.push(pack(431), 1000 + cycle);
  assert(p.reading(1002).quality == Quality::ConstantSignal);
  for (unsigned i = 0; i < count; ++i) p.push(pack(0), 1100);
  assert(p.reading(1100).quality == Quality::Low);
}

static void faultTests() {
  Processor p(4);
  for (const auto quality : {Quality::InitError, Quality::ReadError, Quality::Incomplete, Quality::Overrun}) {
    assert(!p.push(pack(100), 100));
    p.fault(quality);
    assert(p.reading(100).quality == quality);
    assert(p.reading(100).samples == 1 && db10(p.reading(100)) == invalidDb10);
    for (unsigned i = 0; i < 4; ++i)
      assert(p.push(pack(i % 2 ? fullScale / 2 : -fullScale / 2), 200) == (i == 3));
    near(p.reading(200).rms, .5, 1e-12);
  }
  assert(readQuality(false, 0, 640, false) == Quality::ReadError);
  assert(readQuality(false, 4, 640, false) == Quality::Incomplete);
  assert(readQuality(true, 639, 640, false) == Quality::Incomplete);
  assert(readQuality(true, 640, 640, true) == Quality::Overrun);
  assert(readQuality(true, 640, 640, false) == Quality::Valid);
}

static void calibrationTests() {
  FloorCapture f;
  Reading quiet;
  quiet.quality = Quality::Valid;
  quiet.dbfs = -62.3;
  f.start(100);
  // The worker may have timestamped a result before the command acquired the lock.
  f.observe(quiet, 99);
  assert(f.state == FloorCapture::State::Collecting);
  for (unsigned i = 1; i <= 9; ++i) f.observe(quiet, 100 + i * 250);
  assert(f.state == FloorCapture::State::Ready && f.level == -623);
  Store prefs;
  int16_t restored = 0;
  assert(!restoreFloor(prefs, "floor", restored));
  assert(saveFloor(prefs, "floor", f.level));
  assert(restoreFloor(prefs, "floor", restored) && restored == -623);
  assert(!saveFloor(prefs, "floor", -1200));
  prefs.fail = true;
  assert(!saveFloor(prefs, "floor", -500) && restoreFloor(prefs, "floor", restored) && restored == -623);
  prefs.value ^= 0x80000000u;
  assert(!restoreFloor(prefs, "floor", restored));
  f.expire(63000);
  assert(f.state == FloorCapture::State::Idle);
  f.start(100000);
  f.observe(quiet, 100200);
  f.observe(quiet, 100400);
  quiet.dbfs = -55;
  f.observe(quiet, 100600);
  assert(f.state == FloorCapture::State::Rejected);
  f.start(110000);
  quiet.quality = Quality::Clipped;
  f.observe(quiet, 110200);
  assert(f.state == FloorCapture::State::Rejected);
  f.start(120000);
  f.expire(130001);
  assert(f.state == FloorCapture::State::Rejected);
  f.reset(140000);
  assert(f.state == FloorCapture::State::Reset);
}

int main() {
  assert(decode(0x7fffffff) == fullScale - 1 && decode(0x800000ff) == -fullScale);
  assert(decode(pack(-19, 0x5a)) == -19 && decode(pack(411, 0xff)) == 411);
  signalTests(4000);
  signalTests(8000);
  faultTests();
  calibrationTests();
  puts("PASS: acoustic alignment, 250/500 ms DSP, numerical limits, faults, recovery and calibration");
}
