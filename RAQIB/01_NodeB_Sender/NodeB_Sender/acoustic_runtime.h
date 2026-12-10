#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <driver/i2s_std.h>
#include <esp_timer.h>
#include "acoustic.h"
#include "acquisition_state.h"

namespace acoustic_runtime {
constexpr unsigned windowMs = 500; // Select 250 or 500 for field comparison.
static_assert(windowMs == 250 || windowMs == 500, "Supported acoustic windows are 250 or 500 ms");
constexpr unsigned windowSamples = acoustic::sampleRate * windowMs / 1000;
static_assert(windowSamples % acoustic::blockSamples == 0, "Use a whole number of I2S blocks per window");
constexpr uint32_t readTimeoutMs = 40;
constexpr uint32_t settleMs = 300;
constexpr char preferencesNamespace[] = "raqib_mic";
constexpr char floorKey[] = "floor_v1";

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static acoustic::Reading latest{};
static acoustic::FloorCapture calibration;
static uint32_t overflowCount = 0, publishedOverflowCount = 0;
static uint32_t faultCount = 0;
static bool calibrated = false;
static int16_t floor10 = 0;

static uint64_t clockMs() { return uint64_t(esp_timer_get_time()) / 1000; }

static bool IRAM_ATTR onOverflow(i2s_chan_handle_t, i2s_event_data_t*, void*) {
  portENTER_CRITICAL_ISR(&mux);
  ++overflowCount;
  portEXIT_CRITICAL_ISR(&mux);
  return false;
}

static uint32_t overflows() {
  portENTER_CRITICAL(&mux);
  const auto count = overflowCount;
  portEXIT_CRITICAL(&mux);
  return count;
}

static void publish(const acoustic::Reading& r, uint64_t now, uint32_t generation) {
  portENTER_CRITICAL(&mux);
  latest = r;
  publishedOverflowCount = generation;
  if (overflowCount != generation) latest.quality = acoustic::Quality::Overrun;
  if (!latest.valid()) ++faultCount;
  calibration.observe(latest, now);
  portEXIT_CRITICAL(&mux);
}

static acoustic::Reading snapshot() {
  portENTER_CRITICAL(&mux);
  auto result = latest;
  const bool overrun = publishedOverflowCount != overflowCount;
  portEXIT_CRITICAL(&mux);
  if (overrun) result.quality = acoustic::Quality::Overrun;
  else if (result.valid() && clockMs() - result.completedMs > acquisition::soundStaleMs)
    result.quality = acoustic::Quality::Stale;
  return result;
}

static void captureTask(void*) {
  using namespace acoustic;
  Processor processor(windowSamples);
  i2s_chan_handle_t rx = nullptr;
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  channel.dma_desc_num = 6;
  channel.dma_frame_num = blockSamples;
  i2s_std_config_t config{};
  config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sampleRate);
  config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
  config.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;
  config.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = GPIO_NUM_6;
  config.gpio_cfg.ws = GPIO_NUM_7;
  config.gpio_cfg.dout = I2S_GPIO_UNUSED;
  config.gpio_cfg.din = GPIO_NUM_41;
  i2s_event_callbacks_t callbacks{};
  callbacks.on_recv_q_ovf = onOverflow;

  esp_err_t error = i2s_new_channel(&channel, nullptr, &rx);
  if (error == ESP_OK) error = i2s_channel_init_std_mode(rx, &config);
  if (error == ESP_OK) error = i2s_channel_register_event_callback(rx, &callbacks, nullptr);
  if (error == ESP_OK) error = i2s_channel_enable(rx);
  if (error == ESP_OK) {
    uint32_t block[blockSamples];
    uint64_t acceptAfter = clockMs() + settleMs;
    uint32_t generation = overflows();
    for (;;) {
      size_t bytes = 0;
      error = i2s_channel_read(rx, block, sizeof(block), &bytes, readTimeoutMs);
      const uint64_t now = clockMs();
      uint32_t observed = overflows();
      Quality quality = readQuality(error == ESP_OK, bytes, sizeof(block),
                                    observed != generation);
      if (quality == Quality::Valid && now >= acceptAfter) {
        bool completed = false;
        for (uint32_t word : block) completed = processor.push(word, now) || completed;
        observed = overflows();
        if (observed != generation) quality = Quality::Overrun;
        else if (completed) publish(processor.reading(now), now, generation);
      }
      if (quality == Quality::Valid) continue;

      processor.fault(quality);
      publish(processor.reading(now), now, observed);
      // The IDF disable/enable sequence resets the RX queue and DMA cursor.
      error = i2s_channel_disable(rx);
      if (error != ESP_OK) break;
      vTaskDelay(pdMS_TO_TICKS(10));
      error = i2s_channel_enable(rx);
      if (error != ESP_OK) break;
      generation = overflows();
      acceptAfter = clockMs() + settleMs;
    }
  }
  if (rx) i2s_del_channel(rx);
  processor.fault(Quality::InitError);
  const uint64_t now = clockMs();
  publish(processor.reading(now), now, overflows());
  Serial.printf("[MIC] I2S unavailable (%s)\n", esp_err_to_name(error));
  vTaskDelete(nullptr);
}

static void begin() {
  Preferences prefs;
  if (prefs.begin(preferencesNamespace, false)) {
    calibrated = acoustic::restoreFloor(prefs, floorKey, floor10);
    prefs.end();
  }
  if (xTaskCreate(captureTask, "raqib_mic", 4096, nullptr, 1, nullptr) != pdPASS) {
    acoustic::Reading failure;
    failure.quality = acoustic::Quality::InitError;
    publish(failure, clockMs(), 0);
  }
}

struct Details {
  acoustic::Reading reading;
  bool confirmed;
  int16_t floor10;
  uint32_t failures, overruns;
};
static Details details() {
  portENTER_CRITICAL(&mux);
  auto r = latest;
  const bool lost = publishedOverflowCount != overflowCount;
  const Details result{r, calibrated, floor10, faultCount, overflowCount};
  portEXIT_CRITICAL(&mux);
  auto copy = result;
  if (lost) copy.reading.quality = acoustic::Quality::Overrun;
  else if (copy.reading.valid() && clockMs() - copy.reading.completedMs > acquisition::soundStaleMs)
    copy.reading.quality = acoustic::Quality::Stale;
  return copy;
}

static void status() {
  const auto r = snapshot();
  portENTER_CRITICAL(&mux);
  const auto count = faultCount;
  const auto overruns = overflowCount;
  calibration.expire(clockMs());
  const auto stage = calibration.state;
  const int16_t proposed = calibration.level;
  portEXIT_CRITICAL(&mux);
  using State = acoustic::FloorCapture::State;
  Serial.printf("[MIC] %s samples=%u raw_min=%ld raw_max=%ld clipped=%u dc=%.2f rms=%.8f peak=%.6f faults=%lu overruns=%lu",
                acoustic::name(r.quality), r.samples, long(r.minimum), long(r.maximum),
                r.clipped, r.dc, r.rms, r.peak, (unsigned long)count, (unsigned long)overruns);
  if (r.valid()) Serial.printf(" dbfs=%.1f", r.dbfs);
  else Serial.print(" dbfs=unavailable");
  if (calibrated) {
    Serial.printf(" floor_dbfs=%.1f", floor10 / 10.0);
    if (r.valid()) Serial.printf(" relative_db=%.1f", r.dbfs - floor10 / 10.0);
  } else Serial.print(" floor=uncalibrated");
  if (stage == State::Collecting) Serial.print(" proposal=collecting");
  if (stage == State::Rejected) Serial.print(" proposal=rejected");
  if (stage == State::Ready) Serial.printf(" proposal_dbfs=%.1f", proposed / 10.0);
  if (stage == State::Reset) Serial.print(" proposal=reset");
  Serial.println();
}

static bool command(const char* line) {
  using State = acoustic::FloorCapture::State;
  if (strcmp(line, "mic status") == 0) status();
  else if (strcmp(line, "mic calibrate") == 0 || strcmp(line, "mic reset") == 0) {
    const bool reset = strcmp(line, "mic reset") == 0;
    const uint64_t now = clockMs();
    portENTER_CRITICAL(&mux);
    if (reset) calibration.reset(now);
    else calibration.start(now);
    portEXIT_CRITICAL(&mux);
    Serial.println(reset ? "[MIC] reset staged; use mic confirm" : "[MIC] collecting quiet windows; check mic status");
  } else if (strcmp(line, "mic confirm") == 0) {
    portENTER_CRITICAL(&mux);
    calibration.expire(clockMs());
    const auto stage = calibration.state;
    const int16_t level = calibration.level;
    portEXIT_CRITICAL(&mux);
    if (stage != State::Ready && stage != State::Reset) {
      Serial.println("[MIC] no completed calibration or reset to confirm");
      return true;
    }
    Preferences prefs;
    bool saved = false;
    if (prefs.begin(preferencesNamespace, false)) {
      if (stage == State::Reset) saved = !prefs.isKey(floorKey) || prefs.remove(floorKey);
      else saved = acoustic::saveFloor(prefs, floorKey, level);
      prefs.end();
    }
    if (saved) {
      calibrated = stage == State::Ready;
      floor10 = level;
      portENTER_CRITICAL(&mux);
      calibration.state = State::Idle;
      portEXIT_CRITICAL(&mux);
      Serial.println("[MIC] confirmed");
    } else Serial.println("[MIC] Preferences write or verification failed");
  } else if (strcmp(line, "mic") == 0 || strncmp(line, "mic ", 4) == 0) {
    Serial.println("[MIC] use mic status, mic calibrate, mic reset, or mic confirm");
  } else return false;
  return true;
}
} // namespace acoustic_runtime
