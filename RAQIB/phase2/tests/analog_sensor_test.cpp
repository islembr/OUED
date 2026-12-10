#include "analog_sensor.h"
#include <assert.h>
#include <stdio.h>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

using namespace analog_sensor;
constexpr Calibration falling{3900, 1300, Polarity::Falling, false};
constexpr Calibration rising{800, 3000, Polarity::Rising, true};

class MemoryPreferences {
 public:
  bool failWrite = false;
  std::map<std::string, std::vector<unsigned char>> values;
  bool isKey(const char* key) { return values.count(key) != 0; }
  size_t getBytesLength(const char* key) { return values.at(key).size(); }
  size_t putBytes(const char* key, const void* data, size_t size) {
    if (failWrite) return 0;
    const auto* bytes = static_cast<const unsigned char*>(data);
    values[key] = std::vector<unsigned char>(bytes, bytes + size);
    return size;
  }
  size_t getBytes(const char* key, void* data, size_t size) {
    const auto& bytes = values.at(key);
    if (bytes.size() != size) return 0;
    memcpy(data, bytes.data(), size);
    return size;
  }
};

static Reading feed(Channel<>& channel, uint32_t& time, std::initializer_list<int> readings) {
  for (int adc : readings) { time += 50; channel.sample(adc, time); }
  return channel.reading(time);
}

static void testAcquisition() {
  Channel<> sensor;
  uint32_t time = 0;
  sensor.configure(falling);
  auto r = feed(sensor, time, {3900, 3904, 3899, 3898});
  assert(!r.valid() && r.quality == Quality::Warming && r.percent == unavailable);
  r = feed(sensor, time, {3902});
  assert(r.valid() && r.percent == 0 && r.raw == 3902 && r.filtered == 3900);

  // A real wet step earns a majority on the third new sample.
  r = feed(sensor, time, {1300, 1303});
  assert(r.valid() && r.percent == 0);
  r = feed(sensor, time, {1298});
  assert(r.valid() && r.percent == 100 && r.filtered == 1303);
  r = feed(sensor, time, {2598, 2601, 2600, 2603, 2597});
  assert(r.valid() && r.percent == 50 && r.filtered == 2600);
  r = feed(sensor, time, {4095});
  assert(r.valid() && r.raw == 4095 && r.filtered == 2601 && r.percent == 50);
  r = feed(sensor, time, {4087, 4092});
  assert(!r.valid() && r.quality == Quality::HighRail && r.percent == unavailable);
  r = feed(sensor, time, {1300, 1300, 1300});
  assert(r.valid() && r.percent == 100);
  r = feed(sensor, time, {0, 3, 8});
  assert(!r.valid() && r.quality == Quality::LowRail && r.percent == unavailable);

  r = feed(sensor, time, {500, 1100, 1800, 2500, 3300});
  assert(!r.valid() && r.quality == Quality::Unstable && r.filtered == 1800);
  r = feed(sensor, time, {-1});
  assert(r.quality == Quality::AdcError && r.raw == unavailable && r.percent == unavailable);
  r = feed(sensor, time, {4096});
  assert(r.quality == Quality::AdcError);
  r = feed(sensor, time, {1300, 1300, 1300, 1300});
  assert(r.quality == Quality::Warming);
  r = feed(sensor, time, {1300});
  assert(r.valid() && r.percent == 100);
  assert(sensor.reading(time + 1000).valid());
  r = sensor.reading(time + 1001);
  assert(r.quality == Quality::Stale && r.raw == 1300 && r.percent == unavailable);
  time += 1100;
  r = feed(sensor, time, {3900});
  assert(r.quality == Quality::Warming);
  r = feed(sensor, time, {3900, 3900, 3900, 3900});
  assert(r.valid() && r.percent == 0);

  sensor.configure(rising);
  time = UINT32_MAX - 100;
  r = feed(sensor, time, {550, 552, 551, 553, 550});
  assert(r.valid() && r.percent == 0 && sensor.calibration().confirmed);
  r = feed(sensor, time, {3400, 3399, 3401});
  assert(r.valid() && r.percent == 100);
  assert(sensor.reading(time + 1001).quality == Quality::Stale);
  sensor.configure({800, 3000, Polarity::Falling, true});
  r = feed(sensor, time, {800, 800, 800, 800, 800});
  assert(r.quality == Quality::InvalidCalibration && r.filtered == 800 && r.percent == unavailable);

  Channel<3> fast(300, 150);
  fast.configure(rising);
  fast.sample(1900, 100);
  fast.sample(1911, 150);
  fast.sample(3800, 200);
  assert(fast.reading(200).valid() && fast.reading(200).filtered == 1911);
  assert(fast.reading(501).quality == Quality::Stale);
}

static void testCalibration() {
  assert(validCalibration(falling) && validCalibration(rising));
  assert(!validCalibration({3000, 800, Polarity::Rising, true}));
  assert(!validCalibration({800, 3000, Polarity::Falling, true}));
  assert(!validCalibration({800, 800, Polarity::Rising, true}));
  assert(!validCalibration({800, 900, Polarity::Rising, true}));
  assert(!validCalibration({8, 3000, Polarity::Rising, true}));
  assert(!validCalibration({800, 4087, Polarity::Rising, true}));
  assert(!validCalibration({800, 4096, Polarity::Rising, true}));
  uint16_t endpoint = 0;
  assert(parseEndpoint("3900", endpoint) && endpoint == 3900);
  for (const char* bad : {"", "-1", "+1", "4096", "2.1", "42x", "99999999999999"}) {
    assert(!parseEndpoint(bad, endpoint));
  }

  MemoryPreferences nvs;
  Calibration loadedRain = falling;
  assert(restore(nvs, "rain_v1", loadedRain) && !loadedRain.confirmed && nvs.values.empty());
  const Calibration confirmedRain{3700, 1450, Polarity::Falling, true};
  PendingCalibration rain, soil;
  assert(rain.stage(confirmedRain, UINT32_MAX - 100));
  assert(soil.stage(rising, 5));
  Calibration candidate{};
  assert(!rain.take(61000, candidate));
  assert(soil.take(110, candidate) && persist(nvs, "soil_v1", candidate));
  assert(rain.stage(confirmedRain, UINT32_MAX - 100) && rain.take(100, candidate));
  assert(!rain.take(200, loadedRain));
  assert(persist(nvs, "rain_v1", candidate));
  assert(!rain.stage({800, 810, Polarity::Rising, true}, 100));

  // Simulate reboot by recreating both configurations and acquisition filters.
  Channel<> rebootedRain, rebootedSoil;
  Calibration loadedSoil = falling;
  loadedRain = falling;
  assert(restore(nvs, "rain_v1", loadedRain) && restore(nvs, "soil_v1", loadedSoil));
  assert(loadedRain.confirmed && loadedRain.dry == 3700 && loadedRain.wet == 1450);
  assert(loadedSoil.confirmed && loadedSoil.polarity == Polarity::Rising);
  rebootedRain.configure(loadedRain);
  rebootedSoil.configure(loadedSoil);
  uint32_t time = 0;
  assert(feed(rebootedRain, time, {3700, 3700, 3700, 3700, 3700}).percent == 0);
  assert(feed(rebootedSoil, time, {3000, 3000, 3000, 3000, 3000}).percent == 100);

  assert(persist(nvs, "rain_v1", falling)); // Explicit confirmed reset writes provisional defaults.
  assert(restore(nvs, "rain_v1", loadedRain) && !loadedRain.confirmed && loadedRain.dry == 3900);
  assert(restore(nvs, "soil_v1", loadedSoil) && loadedSoil.confirmed && loadedSoil.wet == 3000);
  nvs.failWrite = true;
  assert(!persist(nvs, "rain_v1", confirmedRain));
  assert(restore(nvs, "rain_v1", loadedRain) && !loadedRain.confirmed);
  nvs.values["rain_v1"][1] ^= 1;
  assert(!restore(nvs, "rain_v1", loadedRain));
  rebootedRain.configure(loadedRain, false);
  assert(rebootedRain.reading(time).quality == Quality::InvalidCalibration);
  assert(restore(nvs, "soil_v1", loadedSoil));
}

int main() {
  testAcquisition();
  testCalibration();
  puts("PASS: ADC values, noise, steps, rails, stale and recovery, calibration validation and independent simulated reboot");
}
