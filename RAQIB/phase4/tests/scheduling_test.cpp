#include "acquisition_state.h"
#include <assert.h>
#include <stdio.h>

using namespace acquisition;
int main() {
  Schedule rain(100), soil(250), water(100), display(500);
  unsigned nr = 0, ns = 0, nw = 0, nd = 0;
  for (uint32_t t = 0; t <= 1000; ++t) {
    nr += rain.take(t); ns += soil.take(t); nw += water.take(t); nd += display.take(t);
  }
  assert(nr == 11 && ns == 5 && nw == 11 && nd == 3);
  Schedule wrap(100);
  assert(wrap.take(UINT32_MAX - 49));
  assert(!wrap.take(49));
  assert(wrap.take(50));
  assert(!wrap.take(51));
  // Synchronous radio blocks main-owned acquisition, with skipped slots counted.
  Schedule blocked(100);
  assert(blocked.take(0));
  assert(blocked.take(1500));
  assert(blocked.missed == 14 && blocked.maximumDelayMs == 1400);
  assert(!blocked.take(1501));
  assert(blocked.take(1600));
  Schedule workerRain(100), workerSoil(250);
  unsigned rainDuringRadio = 0, soilDuringRadio = 0;
  for (uint32_t t = 0; t <= 1500; t += 10) {
    rainDuringRadio += workerRain.take(t);
    soilDuringRadio += workerSoil.take(t);
  }
  assert(rainDuringRadio == 16 && soilDuringRadio == 7);
  // A new calibration starts an empty filter without renewing the old timestamp.
  analog_sensor::Channel<> calibrated;
  calibrated.configure({3900, 1300, analog_sensor::Polarity::Falling, true});
  for (unsigned i = 0; i < 5; ++i) calibrated.sample(2600, i * 100);
  assert(calibrated.reading(400).valid());
  calibrated.configure({3700, 1400, analog_sensor::Polarity::Falling, true});
  assert(!calibrated.reading(401).valid());
  for (unsigned i = 0; i < 5; ++i) calibrated.sample(1400, 500 + i * 100);
  assert(calibrated.reading(900).valid() && calibrated.reading(900).percent == 100);
  Snapshot original;
  original.sequence = 9;
  original.waterTime = {true, 100, 0};
  original.rainTime = {true, 900, 0};
  original.soilTime = {true, 1000, 0};
  original.soundTime = {true, 1000, 0};
  original.water.valid = true; original.water.status = water::Empty; original.water.depthCm = 0;
  original.rain.quality = original.soil.quality = analog_sensor::Quality::Valid;
  original.rain.percent = 0; original.soil.percent = 100;
  original.sound.quality = acoustic::Quality::Valid; original.sound.dbfs = -30;
  Snapshot transmitted = original;
  original.soil.percent = 25;
  transmitted.age(1101);
  assert(!transmitted.water.valid && transmitted.water.depthCm == -1);
  assert(transmitted.soil.percent == 100 && transmitted.soil.valid());
  assert(transmitted.createdMs == 1101 && transmitted.waterTime.sourceMs == 100);
  assert(transmitted.waterTime.ageMs == 1001 && transmitted.sequence == 9);
  transmitted.age(2601);
  assert(!transmitted.rain.valid() && !transmitted.soil.valid() && !transmitted.sound.valid());
  assert(transmitted.rain.percent == analog_sensor::unavailable);
  assert(transmitted.rainTime.sourceMs == 900); // Retransmitting never changes source time.
  original.rainTime = {true, 2700, 0};
  original.rain.quality = analog_sensor::Quality::Valid; original.rain.percent = 0;
  original.age(2701);
  assert(original.rain.valid() && original.rain.percent == 0);
  Snapshot reboot;
  reboot.age(1);
  assert(!reboot.water.valid && !reboot.rain.valid() && !reboot.sound.valid());
  assert(reboot.waterTime.ageMs == UINT64_MAX && reboot.sequence == 0);
  Timing timing;
  timing.record(100, 30100); timing.record(100100, 100200);
  assert(timing.calls == 2 && timing.maxDurationUs == 30000 && timing.maxIntervalUs == 100000);
  puts("PASS: independent schedules, rollover, missed slots, radio stalls, immutable snapshots, freshness and reboot");
}
