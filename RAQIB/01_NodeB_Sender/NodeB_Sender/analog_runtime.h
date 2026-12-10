#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <esp_adc/adc_oneshot.h>
#include "analog_sensor.h"
#include "acquisition_state.h"
#include <esp_timer.h>

namespace analog_runtime {
using namespace analog_sensor;

constexpr uint32_t workerPeriodMs = 10;
constexpr uint32_t staleMs = acquisition::analogStaleMs;
constexpr unsigned windowSize = 5;
constexpr uint16_t agreementCounts = 500;
constexpr char calibrationNamespace[] = "raqib_adc";

struct Sensor {
  Sensor(const char* label, const char* key, Calibration defaults)
    : label(label), key(key), defaults(defaults), channel(staleMs, agreementCounts) {}
  const char* label;
  const char* key;
  const Calibration defaults;
  Channel<windowSize> channel;
  PendingCalibration pending;
  adc_channel_t adcChannel = ADC_CHANNEL_0;
  bool adcReady = false, sampled = false;
  uint32_t generation = 0;
  uint64_t sourceMs = 0;
  acquisition::Timing timing;
  acquisition::Schedule schedule{100};
};

static Sensor rain("rain", "rain_v1", {3900, 1300, Polarity::Falling, false});
static Sensor soil("soil", "soil_v1", {3800, 1200, Polarity::Falling, false});
static portMUX_TYPE sampleMux = portMUX_INITIALIZER_UNLOCKED;
static adc_oneshot_unit_handle_t adc = nullptr;

static void configure(Sensor& sensor, Calibration calibration, bool storageOk = true) {
  portENTER_CRITICAL(&sampleMux);
  ++sensor.generation;
  sensor.sampled = false;
  sensor.channel.configure(calibration, storageOk);
  portEXIT_CRITICAL(&sampleMux);
}

static void loadCalibration(Sensor& sensor, Preferences& prefs, bool opened) {
  Calibration config = sensor.defaults;
  const bool ok = opened && restore(prefs, sensor.key, config);
  configure(sensor, config, ok);
  Serial.printf("[ADC] %s calibration=%s\n", sensor.label,
                !ok ? "INVALID" : config.confirmed ? "CONFIRMED" : "PROVISIONAL");
}

static bool saveCalibration(Sensor& sensor, Calibration config) {
  Preferences prefs;
  const bool opened = prefs.begin(calibrationNamespace, false);
  const bool stored = opened && persist(prefs, sensor.key, config);
  if (opened) prefs.end();
  // A failed write or readback must not present the proposed value as confirmed.
  configure(sensor, config, stored);
  return stored;
}

static bool configurePin(Sensor& sensor, int pin) {
  adc_unit_t unit;
  adc_oneshot_chan_cfg_t channel{};
  channel.bitwidth = ADC_BITWIDTH_12;
  channel.atten = ADC_ATTEN_DB_12;
  return adc_oneshot_io_to_channel(pin, &unit, &sensor.adcChannel) == ESP_OK && unit == ADC_UNIT_1 &&
         adc_oneshot_config_channel(adc, sensor.adcChannel, &channel) == ESP_OK;
}

static int readAdc(const Sensor& sensor) {
  int raw = -1;
  return sensor.adcReady && adc_oneshot_read(adc, sensor.adcChannel, &raw) == ESP_OK ? raw : -1;
}

static void acquire(Sensor& sensor) {
  const uint32_t now = millis();
  portENTER_CRITICAL(&sampleMux);
  const bool due = sensor.schedule.take(now);
  if (!due) { portEXIT_CRITICAL(&sampleMux); return; }
  const uint32_t generation = sensor.generation;
  portEXIT_CRITICAL(&sampleMux);
  const uint64_t start = esp_timer_get_time();
  const int code = readAdc(sensor);
  const uint64_t end = esp_timer_get_time();
  portENTER_CRITICAL(&sampleMux);
  sensor.timing.record(start, end);
  if (generation == sensor.generation) {
    sensor.channel.sample(code, uint32_t(end / 1000));
    sensor.sourceMs = end / 1000;
    sensor.sampled = true;
  }
  portEXIT_CRITICAL(&sampleMux);
}

static void sampleTask(void*) {
  TickType_t scheduled = xTaskGetTickCount();
  for (;;) {
    acquire(rain);
    acquire(soil);
    const TickType_t now = xTaskGetTickCount();
    if (TickType_t(now - scheduled) >= pdMS_TO_TICKS(workerPeriodMs)) scheduled = now;
    vTaskDelayUntil(&scheduled, pdMS_TO_TICKS(workerPeriodMs));
  }
}

static void begin(int rainPin, int soilPin) {
  rain.schedule = acquisition::Schedule(acquisition::rainPeriodMs);
  soil.schedule = acquisition::Schedule(acquisition::soilPeriodMs);
  Preferences prefs;
  const bool opened = prefs.begin(calibrationNamespace, false);
  loadCalibration(rain, prefs, opened);
  loadCalibration(soil, prefs, opened);
  if (opened) prefs.end();

  adc_oneshot_unit_init_cfg_t unit{};
  unit.unit_id = ADC_UNIT_1;
  if (adc_oneshot_new_unit(&unit, &adc) == ESP_OK) {
    rain.adcReady = configurePin(rain, rainPin);
    soil.adcReady = configurePin(soil, soilPin);
  }
  Serial.printf("[ADC] GPIO%d rain %s, GPIO%d soil %s\n", rainPin, rain.adcReady ? "ready" : "init failed",
                soilPin, soil.adcReady ? "ready" : "init failed");
  if (xTaskCreate(sampleTask, "raqib_adc", 3072, nullptr, 1, nullptr) != pdPASS) {
    Serial.println("[ADC] sampling task failed; analog percentages unavailable");
    rain.adcReady = soil.adcReady = false;
    acquire(rain);
    acquire(soil);
  }
}

struct Snapshot {
  Reading rain, soil;
  Calibration rainCalibration, soilCalibration;
  acquisition::Stamp rainTime, soilTime;
  acquisition::Timing rainTiming, soilTiming;
  uint32_t rainDelayMs, soilDelayMs, rainMissed, soilMissed;
};
static Snapshot snapshot() {
  portENTER_CRITICAL(&sampleMux);
  const uint32_t now = uint32_t(uint64_t(esp_timer_get_time()) / 1000);
  const Snapshot values{rain.channel.reading(now), soil.channel.reading(now),
    rain.channel.calibration(), soil.channel.calibration(),
    {rain.sampled, rain.sourceMs, UINT64_MAX}, {soil.sampled, soil.sourceMs, UINT64_MAX},
    rain.timing, soil.timing, rain.schedule.maximumDelayMs, soil.schedule.maximumDelayMs,
    rain.schedule.missed, soil.schedule.missed};
  portEXIT_CRITICAL(&sampleMux);
  return values;
}

static int printable(uint16_t value) { return value == unavailable ? -1 : int(value); }

static void report(Sensor& sensor) {
  portENTER_CRITICAL(&sampleMux);
  const auto reading = sensor.channel.reading(millis());
  const auto config = sensor.channel.calibration();
  portEXIT_CRITICAL(&sampleMux);
  Serial.printf("[ADC] %s quality=%s calibration=%s dry=%u wet=%u polarity=%s raw=%d filtered=%d pct=%d\n",
                sensor.label, qualityName(reading.quality),
                reading.quality == Quality::InvalidCalibration ? "INVALID" : config.confirmed ? "CONFIRMED" : "PROVISIONAL",
                unsigned(config.dry), unsigned(config.wet), config.polarity == Polarity::Rising ? "rising" : "falling",
                printable(reading.raw), printable(reading.filtered), printable(reading.percent));
}

static void usage() {
  Serial.println("[ADC] analog <rain|soil> <status|set rising|falling DRY WET|reset|confirm>");
}

static void command(char* line) {
  char* context = nullptr;
  strtok_r(line, " \t", &context); // analog
  const char* name = strtok_r(nullptr, " \t", &context);
  Sensor* sensor = name && !strcmp(name, "rain") ? &rain : name && !strcmp(name, "soil") ? &soil : nullptr;
  const char* action = strtok_r(nullptr, " \t", &context);
  if (!sensor || !action) { usage(); return; }

  if (!strcmp(action, "set")) {
    sensor->pending.armed = false;
    const char* direction = strtok_r(nullptr, " \t", &context);
    const char* dry = strtok_r(nullptr, " \t", &context);
    const char* wet = strtok_r(nullptr, " \t", &context);
    const bool rising = direction && !strcmp(direction, "rising");
    Calibration config{0, 0, rising ? Polarity::Rising : Polarity::Falling, true};
    if ((!rising && (!direction || strcmp(direction, "falling"))) || !parseEndpoint(dry, config.dry) ||
        !parseEndpoint(wet, config.wet) || strtok_r(nullptr, " \t", &context) ||
        !sensor->pending.stage(config, millis())) {
      Serial.println("[ADC] invalid endpoints or polarity; no proposal retained");
      return;
    }
    Serial.printf("[ADC] %s proposed %s dry=%u wet=%u; analog %s confirm within 60 s\n",
                  sensor->label, direction, unsigned(config.dry), unsigned(config.wet), sensor->label);
    return;
  }

  if (strtok_r(nullptr, " \t", &context)) { usage(); return; }
  if (!strcmp(action, "status")) {
    report(*sensor);
  } else if (!strcmp(action, "reset")) {
    sensor->pending.stage(sensor->defaults, millis());
    Serial.printf("[ADC] %s provisional defaults proposed; analog %s confirm within 60 s\n",
                  sensor->label, sensor->label);
  } else if (!strcmp(action, "confirm")) {
    Calibration config{};
    if (!sensor->pending.take(millis(), config)) {
      Serial.println("[ADC] no current proposal for this sensor");
    } else if (saveCalibration(*sensor, config)) {
      Serial.printf("[ADC] %s calibration saved (%s); collecting fresh samples\n", sensor->label,
                    config.confirmed ? "confirmed" : "provisional defaults");
    } else {
      Serial.printf("[ADC] %s calibration storage failed; percentage unavailable\n", sensor->label);
    }
  } else {
    usage();
  }
}
} // namespace analog_runtime
