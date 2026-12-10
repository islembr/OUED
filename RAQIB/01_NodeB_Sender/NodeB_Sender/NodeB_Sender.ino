// =====================================================================
//  NODE B - SENDER  (LoRa connection-strength + latency tester)
//
//  Sends a ping packet with a sequence number to Node B.
//  Node B replies immediately ("pong") and puts the RSSI/SNR it
//  measured on A's packet inside the reply.
//
//  Node A therefore measures, for every ping:
//    * RTT latency    - time from ping TX to pong RX (ms)
//                       one-way latency ~= RTT / 2
//    * RSSI/SNR up    - A's signal as measured by B  (A -> B direction)
//    * RSSI/SNR down  - B's pong as measured by A   (B -> A direction)
//    * packet loss    - pings that got no pong before the timeout
//
//  Hardware: ESP32-S3 + SX1262 + SSD1306 OLED (same wiring as before)
//    SPI: SCK=9  MISO=11  MOSI=10  CS=8 | DIO1=14  RST=12  BUSY=13
//    OLED I2C: SDA=17  SCL=18  addr 0x3C, reset=21, power pin=36 (LOW)
//
//  IMPORTANT: the radio settings below MUST be identical on both nodes.
// =====================================================================

#include <RadioLib.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include "water_level.h"
#include "analog_runtime.h"
#include "acoustic_runtime.h"
#include "acquisition_state.h"
#include <esp_system.h>
#include "link_runtime.h"
#include <stdlib.h>
#include <ctype.h>
#include "mbedtls/gcm.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/ecp.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/md.h"

// -------------------- Radio settings (both nodes!) --------------------
#define RF_FREQ_HZ      433920000UL   // 433.92 MHz
#define RF_BW_HZ        500000UL      // 500 kHz (fast/low-latency mode; 125 kHz = longer range, ~111ms)
#define RF_SF           6             // spreading factor (6=very fast/lowest latency, 7=balanced, 12=longest range)
#define RF_CR           5             // coding rate 4/5
#define RF_SYNC_WORD    0x12
#define RF_POWER_DBM    5             // TX power. Raise BOTH nodes together for longer range tests.
#define RF_PREAMBLE     8

// -------------------- Test settings -----------------------------------
#define PING_GAP_MS         200     // pause after each pong/timeout
#define SUMMARY_EVERY       20      // print a SUMMARY line every N pings
#define DIO1_PIN            14
#define BUTTON_PIN          0
// Ultrasonic HC-SR04 (4-pin): VCC->5V pin, GND->GND, TRIG->GPIO4,
// ECHO->10k resistor->GPIO5 with 20k resistor GPIO5->GND (5V divider!)
#define US_TRIG_PIN         4
#define US_ECHO_PIN         5
// Rain sensor (MH-RD w/ LM393): AO -> GPIO2, VCC 3.3V. AO falls as rain increases.
#define RAIN_AO_PIN         2
// Soil moisture (LM393 module): AO -> GPIO3, VCC 3.3V.
// Default resistive fork: AO falls as soil gets wetter (dry=high, wet=low).
// Confirm the actual probe polarity with the analog soil calibration command.
#define SOIL_AO_PIN         3

SX1262 radio = new Module(8, 14, 12, 13);
Adafruit_SSD1306 display(128, 64, &Wire, 21);

// ---- Security v2: PSK-authenticated ephemeral X25519 + AES-256-GCM ----
// Long-term PSK only AUTHENTICATES the handshake (HMAC proofs). Data keys
// are fresh ephemeral X25519 session keys (HKDF), erased after derivation,
// giving forward secrecy. Rekey every 200 pings (Node A drives).
// WARNING: PSK extractable from firmware dump (physical access accepted).
// PSK is provisioned locally; never commit secrets.local.h.
static mbedtls_gcm_context txGcm;
static mbedtls_gcm_context rxGcm;
static uint64_t txCounter = 1;
static uint64_t rxLastCounter = 0;

// ---- v2 session crypto state ----
#include "secrets.local.h"
static mbedtls_entropy_context entropyCtx;
static mbedtls_ctr_drbg_context ctrCtx;
static bool rngReady = false;
static uint8_t hsAuthKey[32];
static mbedtls_ecp_group ecdhGrp;
static bool ecdhGrpLoaded = false;
static mbedtls_mpi ephPriv;
static bool ephPrivLoaded = false;
static uint8_t hsInitNonce[8], hsRespNonce[8], hsInitPub[32], hsRespPub[32];
static bool hsHasInit = false, hsHasResp = false;
static bool sessionActive = false;
static uint32_t sessionOk = 0;
static uint32_t consecTimeouts = 0;

static int hkdf32(const uint8_t *ikm, size_t ikmLen, const uint8_t *salt, size_t saltLen,
                  const char *info, uint8_t out[32]) {
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  uint8_t prk[32];
  int ret = mbedtls_hkdf_extract(md, salt, saltLen, ikm, ikmLen, prk);
  if (ret != 0) return ret;
  return mbedtls_hkdf_expand(md, prk, 32, (const unsigned char *)info, strlen(info), out, 32);
}
static void hmacSha256(const uint8_t *key, const uint8_t *data, size_t len, uint8_t out[32]) {
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  mbedtls_md_hmac(md, key, 32, data, len, out);
}
static bool constTimeEq(const uint8_t *a, const uint8_t *b, size_t n) {
  uint8_t diff = 0;
  for (size_t i = 0; i < n; i++) diff |= a[i] ^ b[i];
  return diff == 0;
}
static bool randomBytes(uint8_t *out, size_t n) {
  return rngReady && mbedtls_ctr_drbg_random(&ctrCtx, out, n) == 0;
}
static void eraseEphemeral() {
  if (ephPrivLoaded) { mbedtls_mpi_free(&ephPriv); ephPrivLoaded = false; }
}
static bool genEphemeral(uint8_t pubOut[32]) {
  eraseEphemeral();
  mbedtls_mpi_init(&ephPriv);
  mbedtls_ecp_point pubPt;
  mbedtls_ecp_point_init(&pubPt);
  int ret = mbedtls_ecdh_gen_public(&ecdhGrp, &ephPriv, &pubPt, mbedtls_ctr_drbg_random, &ctrCtx);
  size_t olen = 0;
  if (ret == 0) ret = mbedtls_ecp_point_write_binary(&ecdhGrp, &pubPt, MBEDTLS_ECP_PF_UNCOMPRESSED, &olen, pubOut, 32);
  mbedtls_ecp_point_free(&pubPt);
  ephPrivLoaded = (ret == 0);
  if (ret != 0) mbedtls_mpi_free(&ephPriv);
  return ret == 0;
}
static bool computeSharedSecret(const uint8_t peerPub[32], uint8_t secret[32]) {
  mbedtls_ecp_point peer;
  mbedtls_ecp_point_init(&peer);
  mbedtls_mpi z;
  mbedtls_mpi_init(&z);
  int ret = mbedtls_ecp_point_read_binary(&ecdhGrp, &peer, peerPub, 32);
  if (ret == 0) ret = mbedtls_ecdh_compute_shared(&ecdhGrp, &z, &peer, &ephPriv, mbedtls_ctr_drbg_random, &ctrCtx);
  if (ret == 0) ret = mbedtls_mpi_write_binary_le(&z, secret, 32);
  mbedtls_mpi_free(&z);
  mbedtls_ecp_point_free(&peer);
  if (ret != 0) return false;
  uint8_t any = 0;
  for (int i = 0; i < 32; i++) any |= secret[i];
  return any != 0;
}
static bool activateSessionKeys(const uint8_t *kAB, const uint8_t *kBA, bool initiator) {
  // Fully reset GCM contexts before loading new session keys: reusing a
  // context across setkey calls without free/init left stale HW state
  // when only one side rebooted (auth fails despite identical keys).
  mbedtls_gcm_free(&txGcm);
  mbedtls_gcm_init(&txGcm);
  mbedtls_gcm_free(&rxGcm);
  mbedtls_gcm_init(&rxGcm);
  int ret;
  if (initiator) {
    ret = mbedtls_gcm_setkey(&txGcm, MBEDTLS_CIPHER_ID_AES, kAB, 256);
    if (ret == 0) ret = mbedtls_gcm_setkey(&rxGcm, MBEDTLS_CIPHER_ID_AES, kBA, 256);
  } else {
    ret = mbedtls_gcm_setkey(&txGcm, MBEDTLS_CIPHER_ID_AES, kBA, 256);
    if (ret == 0) ret = mbedtls_gcm_setkey(&rxGcm, MBEDTLS_CIPHER_ID_AES, kAB, 256);
  }
  if (ret != 0) return false;
  txCounter = 1;
  rxLastCounter = 0;
  sessionActive = true;
  sessionOk = 0;
  consecTimeouts = 0;
  return true;
}
static bool deriveSessionKeys(bool initiator) {
  uint8_t secret[32];
  if (!computeSharedSecret(initiator ? hsRespPub : hsInitPub, secret)) return false;
  uint8_t transcript[85];
  memcpy(transcript, "L2HS1", 5);
  memcpy(transcript + 5, hsInitNonce, 8);
  memcpy(transcript + 13, hsRespNonce, 8);
  memcpy(transcript + 21, hsInitPub, 32);
  memcpy(transcript + 53, hsRespPub, 32);
  uint8_t master[32], kAB[32], kBA[32];
  int ret = hkdf32(secret, 32, transcript, sizeof(transcript), "session-master", master);
  if (ret == 0) ret = hkdf32(master, 32, transcript, sizeof(transcript), "A-TO-B", kAB);
  if (ret == 0) ret = hkdf32(master, 32, transcript, sizeof(transcript), "B-TO-A", kBA);
  bool ok = (ret == 0) && activateSessionKeys(kAB, kBA, initiator);
  memset(secret, 0, sizeof(secret));
  memset(master, 0, sizeof(master));
  memset(kAB, 0, sizeof(kAB));
  memset(kBA, 0, sizeof(kBA));
  memset(transcript, 0, sizeof(transcript));
  eraseEphemeral();
  return ok;
}
static void buildProof1(const uint8_t *initNonce, const uint8_t *initPub, uint8_t proof[32]) {
  uint8_t buf[43];
  memcpy(buf, "HS1", 3);
  memcpy(buf + 3, initNonce, 8);
  memcpy(buf + 11, initPub, 32);
  hmacSha256(hsAuthKey, buf, sizeof(buf), proof);
}
static void buildProof2(const uint8_t *initNonce, const uint8_t *respNonce,
                        const uint8_t *initPub, const uint8_t *respPub, uint8_t proof[32]) {
  uint8_t buf[83];
  memcpy(buf, "HS2", 3);
  memcpy(buf + 3, initNonce, 8);
  memcpy(buf + 11, respNonce, 8);
  memcpy(buf + 19, initPub, 32);
  memcpy(buf + 51, respPub, 32);
  hmacSha256(hsAuthKey, buf, sizeof(buf), proof);
}

static void putU16LE(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void putU32LE(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (v >> (8 * i)) & 0xFF; }
static void putU64LE(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (v >> (8 * i)) & 0xFF; }
static uint16_t getU16LE(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static int16_t getI16LE(const uint8_t *p) { return (int16_t)getU16LE(p); }
static uint32_t getU32LE(const uint8_t *p) { uint32_t v = 0; for (int i = 3; i >= 0; i--) v = (v << 8) | p[i]; return v; }
static int32_t getI32LE(const uint8_t *p) { return (int32_t)getU32LE(p); }
static uint64_t getU64LE(const uint8_t *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | p[i]; return v; }

static bool initCrypto() {
  mbedtls_entropy_init(&entropyCtx);
  mbedtls_ctr_drbg_init(&ctrCtx);
  if (mbedtls_ctr_drbg_seed(&ctrCtx, mbedtls_entropy_func, &entropyCtx,
                            (const unsigned char *)"lora2", 5) != 0) return false;
  rngReady = true;
  if (hkdf32(PSK, 32, (const uint8_t *)"LORA2-HS-AUTH", 13, "handshake-auth", hsAuthKey) != 0) return false;
  mbedtls_gcm_init(&txGcm);
  mbedtls_gcm_init(&rxGcm);
  mbedtls_ecp_group_init(&ecdhGrp);
  if (mbedtls_ecp_group_load(&ecdhGrp, MBEDTLS_ECP_DP_CURVE25519) != 0) return false;
  ecdhGrpLoaded = true;
  return true;
}

static int encryptPacket(mbedtls_gcm_context *ctx, char type, uint64_t ctr,
                         const uint8_t *plain, size_t plainLen,
                         uint8_t *out, size_t outCap, size_t *outLen) {
  if (outCap < 9 + plainLen + 16) return -1;
  uint8_t header[9];
  header[0] = (uint8_t)type;
  putU64LE(header + 1, ctr);
  for (int i = 0; i < 9; i++) out[i] = header[i];  // header (type+counter) is transmitted too!
  uint8_t nonce[12] = {0};
  nonce[0] = (uint8_t)type;
  for (int i = 0; i < 8; i++) nonce[1 + i] = (ctr >> (8 * i)) & 0xFF;
  int ret = mbedtls_gcm_crypt_and_tag(ctx, MBEDTLS_ENCRYPT, plainLen, nonce, 12,
                                      header, sizeof(header), plain, out + 9, 16,
                                      out + 9 + plainLen);
  if (ret == 0) *outLen = 9 + plainLen + 16;
  return ret;
}

// returns 0 = authenticated OK, -2 = replay/old counter, other = reject
static int decryptPacket(mbedtls_gcm_context *ctx, const uint8_t *pkt, size_t pktLen,
                         char expectedType, uint8_t *plain, size_t plainCap) {
  if (pktLen < 25 || pkt[0] != (uint8_t)expectedType) return -1;
  size_t cipherLen = pktLen - 9 - 16;
  if (plainCap < cipherLen) return -1;
  uint64_t ctr = getU64LE(pkt + 1);
  if (ctr <= rxLastCounter) {
    Serial.printf("[CRYPTO] replay dropped ctr=%llu last=%llu\n",
                  (unsigned long long)ctr, (unsigned long long)rxLastCounter);
    return -2;
  }
  uint8_t nonce[12] = {0};
  nonce[0] = pkt[0];
  for (int i = 0; i < 8; i++) nonce[1 + i] = pkt[1 + i];
  int ret = mbedtls_gcm_auth_decrypt(ctx, cipherLen, nonce, 12, pkt, 9,
                                     pkt + 9 + cipherLen, 16, pkt + 9, plain);
  if (ret == 0) rxLastCounter = ctr;
  return ret;
}

// -------------------- Statistics --------------------------------------
static uint32_t seq          = 0;
static bool ultrasonicMode   = true;  // B sender: ultrasonic always on
static int  lastButtonState  = HIGH;
static water::Acquisition waterLevel;
static bool usValid = false;
static float usDistanceCm = -1, usWaterDepthCm = -1;
static uint8_t usStatus = water::Uncalibrated;
static uint32_t usEchoUs = 0;
static float pendingHeight = -1;
static uint32_t pendingSince = 0;

static void syncWater() {
  const water::Reading &r = waterLevel.reading;
  usValid = r.valid; usStatus = r.status;
  usDistanceCm = r.rawCm; usWaterDepthCm = r.depthCm; usEchoUs = r.echoUs;
}
static void loadCalibration() {
  Preferences prefs;
  water::Calibration r = {};
  bool ok = prefs.begin("raqib_us", true);
  bool loaded = ok && prefs.getBytesLength("cal_v1") == sizeof(r) &&
                prefs.getBytes("cal_v1", &r, sizeof(r)) == sizeof(r) &&
                water::confirmed(r, waterLevel.cfg);
  if (ok) prefs.end();
  if (loaded) waterLevel.setHeight(r.height);
  else waterLevel.clearHeight();
  syncWater();
  Serial.println(loaded ? "[US] confirmed mounting height restored" :
    "[US] UNCALIBRATED: legacy usbase ignored; use mount <cm>, then confirm");
}
static void calibrationCommand(const char *cmd) {
  if (ultrasonicMode) waterLevel.expire(millis());
  if (!strcmp(cmd, "u") || !strcmp(cmd, "U")) {
    ultrasonicMode = !ultrasonicMode;
    if (ultrasonicMode) waterLevel.reset(); else waterLevel.disable();
  } else if (!strncmp(cmd, "mount ", 6)) {
    pendingHeight = -1;
    char *end;
    float h = strtof(cmd + 6, &end);
    while (isspace((unsigned char)*end)) ++end;
    if (end == cmd + 6 || *end || !water::heightValid(h, waterLevel.cfg)) {
      Serial.printf("[US] invalid height; finite cm required within %.1f..%.1f cm\n",
                    waterLevel.cfg.minCm, waterLevel.cfg.maxCm);
    } else {
      pendingHeight = h; pendingSince = millis();
      Serial.printf("[US] proposed mounting height %.2f cm; type confirm within 60s to save\n", h);
    }
  } else if (!strcmp(cmd, "confirm")) {
    if (!water::heightValid(pendingHeight, waterLevel.cfg) || uint32_t(millis()-pendingSince) > 60000) {
      pendingHeight = -1;
      Serial.println("[US] no current proposal; use mount <cm> first");
    } else {
      water::Calibration r = water::calibration(pendingHeight), check = {};
      Preferences prefs;
      bool opened = prefs.begin("raqib_us", false);
      bool saved = opened && prefs.putBytes("cal_v1", &r, sizeof(r)) == sizeof(r) &&
        prefs.getBytesLength("cal_v1") == sizeof(check) &&
        prefs.getBytes("cal_v1", &check, sizeof(check)) == sizeof(check) &&
        water::confirmed(check, waterLevel.cfg) && check.height == r.height;
      if (opened) prefs.end();
      if (saved) waterLevel.setHeight(r.height);
      else waterLevel.clearHeight(); // uncertain storage must not yield valid depth
      pendingHeight = -1;
      Serial.println(saved ? "[US] mounting height confirmed and saved; collecting fresh samples" :
                             "[US] calibration storage FAILED; depth invalid");
    }
  } else if (!strcmp(cmd, "status")) {
    Serial.printf("[US] %s height=%.2f cm raw=%.2f filtered=%.2f depth=%.2f\n",
      water::name(waterLevel.reading.status), waterLevel.mountingHeight(),
      waterLevel.reading.rawCm, waterLevel.reading.filteredCm, waterLevel.reading.depthCm);
  } else {
    Serial.println("[US] commands (newline terminated): mount <cm>, confirm, status, u. Legacy b disabled.");
  }
  if (!ultrasonicMode) waterLevel.disable();
  syncWater();
}
static uint64_t cumRttSumMs      = 0;
static uint16_t cumRttMin        = 0, cumRttMax = 0;
static float    lastRssiDown     = 0, lastSnrDown = 0;
static unsigned long lastRttMs = 0;  // last measured RTT, sent to B so BOTH OLEDs show latency
static uint32_t sentTotal    = 0;
static uint32_t okTotal      = 0;
static uint32_t lostTotal    = 0;
static uint32_t staleTotal   = 0;   // pong with wrong seq (late/duplicate)

// window stats (reset after every SUMMARY line)
static uint32_t winSent      = 0;
static float    rttSum       = 0, rttMin = 1e9, rttMax = 0;
static float    rssiUpSum    = 0, rssiDownSum = 0;
static float    snrUpSum     = 0, snrDownSum  = 0;
static uint32_t winOk        = 0, winLost = 0;

static void resetWindow() {
  winSent = 0; winOk = 0; winLost = 0;
  rttSum = rttMin = rttMax = 0; rttMin = 1e9;
  rssiUpSum = rssiDownSum = snrUpSum = snrDownSum = 0;
}

static acquisition::Snapshot sensorSnapshot;
static acquisition::Stamp waterStamp;
static acquisition::Timing waterTiming, radioTiming, loopTiming, displayTiming, serviceTiming;
static acquisition::Schedule waterSchedule(acquisition::waterPeriodMs);
static uint32_t snapshotSequence = 0;
static char sourceBoot[17]{};
static unsigned long radioIdleSince = 0;
static bool radioPacing = false;
static uint32_t radioIdleDuration = PING_GAP_MS;
static String displayTitle, displayBig, displayLine1, displayLine2;
static acquisition::Schedule displaySchedule(acquisition::oledPeriodMs);

static void refreshSnapshot() {
  const auto adc = analog_runtime::snapshot();
  const auto mic = acoustic_runtime::details();
  acquisition::Snapshot next;
  next.sequence = ++snapshotSequence;
  if (!next.sequence) {
    snprintf(sourceBoot, sizeof(sourceBoot), "%08lx%08lx",
             (unsigned long)esp_random(), (unsigned long)esp_random());
  }
  memcpy(next.boot, sourceBoot, sizeof(next.boot));
  waterLevel.expire(millis());
  next.water = waterLevel.reading;
  next.waterTime = waterStamp;

  next.waterConfirmed = waterLevel.calibrated();
  next.mountingHeight = waterLevel.mountingHeight();
  next.rain = adc.rain; next.soil = adc.soil;
  next.rainTime = adc.rainTime; next.soilTime = adc.soilTime;
  next.rainCalibration = adc.rainCalibration; next.soilCalibration = adc.soilCalibration;
  next.rainConfirmed = adc.rainCalibration.confirmed;
  next.soilConfirmed = adc.soilCalibration.confirmed;
  next.sound = mic.reading;
  next.soundTime = {mic.reading.samples != 0, mic.reading.completedMs, UINT64_MAX};
  next.soundConfirmed = mic.confirmed; next.noiseFloor10 = mic.floor10;
  next.age(acoustic_runtime::clockMs());
  sensorSnapshot = next; // Main-task owned, consumers receive this complete value.
  usValid = next.water.valid; usStatus = next.water.status;
  usDistanceCm = next.water.rawCm; usWaterDepthCm = next.water.depthCm;
  usEchoUs = next.water.echoUs;
}

static void serviceAcquisition();
static void servicedWait(uint32_t duration) {
  const uint32_t start = millis();
  while (uint32_t(millis() - start) < duration) {
    serviceAcquisition();
    delay(1);
  }
}
static void paceRadio() {
  radioIdleSince = millis();
  // Preserve the old 200 ms sensor dwell plus 200 ms ping gap when enabled.
  radioIdleDuration = PING_GAP_MS + (ultrasonicMode ? 200 : 0);
  radioPacing = true;
}

static void applyLinkSelection();
static void serviceMarkaz();

// -------------------- OLED --------------------------------------------
void show(const String &title, const String &big,
          const String &line1, const String &line2) {
  displayTitle = title; displayBig = big;
  displayLine1 = line1; displayLine2 = line2;
}
static void serviceDisplay() {
  if (displayTitle.length() == 0 || !displaySchedule.take(millis())) return;
  const auto start = uint64_t(esp_timer_get_time());
  const String &title = displayTitle, &big = displayBig;
  const String &line1 = displayLine1, &line2 = displayLine2;
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(title);
  display.drawLine(0, 11, 127, 11, SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(0, 16);
  display.println(big);
  display.setTextSize(1);
  display.setCursor(0, 40);
  display.println(line1);
  display.setCursor(0, 53);
  display.println(line2);
  display.display();
  displayTiming.record(start, uint64_t(esp_timer_get_time()));
}

// -------------------- Radio init (retries, never freezes) -------
bool initRadio() {
  SPI.begin(9, 11, 10, 8);
  radio.tcxoVoltage = RadioLibTCXOVoltage_t::Voltage1V8;

  ConfigLoRa_t config;
  config.frequency       = RF_FREQ_HZ;
  config.bandwidth       = RF_BW_HZ;
  config.spreadingFactor = RF_SF;
  config.codingRate      = RF_CR;
  config.syncWord        = RF_SYNC_WORD;
  config.power           = RF_POWER_DBM;
  config.preambleLength  = RF_PREAMBLE;

  int state = radio.begin(config);
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("[B] LoRa init failed, code=%d, retrying...\n", state);
    show("NODE B - SENDER", "ERROR", "LoRa init failed", "code=" + String(state));
    return false;
  }
  radio.setDio2AsRfSwitch(true);
  return true;
}

void setup() {
  Serial.begin(115200);
  snprintf(sourceBoot, sizeof(sourceBoot), "%08lx%08lx",
           (unsigned long)esp_random(), (unsigned long)esp_random());
  waterLevel.cfg.staleMs = acquisition::waterStaleMs;
  delay(500);
  Serial.println();
  Serial.println("=== NODE B (SENDER) - LoRa range/latency tester ===");
  if (!initCrypto()) {
    Serial.println("[B] AES-GCM init FAILED");
    while (true) delay(1000);
  }
  Serial.println("[B] X25519 session crypto ready (PSK-auth, software only)");
  loadCalibration();

  pinMode(DIO1_PIN, INPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(US_TRIG_PIN, OUTPUT);
  digitalWrite(US_TRIG_PIN, LOW);
  pinMode(US_ECHO_PIN, INPUT);
  analog_runtime::begin(RAIN_AO_PIN, SOIL_AO_PIN);
  pinMode(36, OUTPUT);
  digitalWrite(36, LOW);        // OLED power, active LOW on this board
  delay(100);

  Wire.begin(17, 18);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C, true, false);
  acoustic_runtime::begin();
  show("NODE B - SENDER", "INIT", "Starting LoRa...", "");

  link_runtime::load();
  show("RAQIB LINK", "TX LOCKED", "Use link status", "Confirm mode and RF");
  Serial.println("[LINK] explicit confirmed mode required; acquisition continues");

  // Radio configuration is applied only after a validated mode selection.

  servicedWait(1000);
}

void printSummary() {
  float lossPct = winSent ? (100.0f * winLost / winSent) : 0;
  Serial.printf("SUMMARY-B sent=%lu ok=%lu lost=%lu loss=%.1f%%",
                (unsigned long)winSent, (unsigned long)winOk,
                (unsigned long)winLost, lossPct);
  if (winOk > 0) {
    Serial.printf(" | RTT avg=%.0fmin=%.0fmax=%.0fms"
                  " | RSSI up=%.1f down=%.1f dBm"
                  " | SNR up=%.1f down=%.1f dB",
                  rttSum / winOk, rttMin, rttMax,
                  rssiUpSum / winOk, rssiDownSum / winOk,
                  snrUpSum / winOk, snrDownSum / winOk);
  }
  Serial.println();
}

// PRG button (or typing 'u' in Serial Monitor) toggles LoRa <-> ultrasonic
void checkModeToggle() {
  const int bs = digitalRead(BUTTON_PIN);
  static int candidate = HIGH;
  static uint32_t changedAt = 0;
  if (bs != candidate) { candidate = bs; changedAt = millis(); }
  if (candidate != lastButtonState && uint32_t(millis() - changedAt) >= 30) {
    lastButtonState = candidate;
    if (candidate == LOW) {
      ultrasonicMode = !ultrasonicMode;
      if (ultrasonicMode) waterLevel.reset(); else waterLevel.disable();
      waterStamp.sampled = false;
    }
  }
  // Bounded line parser: overflow discards the entire command, never executes a suffix.
  static char line[64];
  static size_t used = 0;
  static bool overflow = false;
  unsigned budget = 64;
  while (budget-- && Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (overflow) Serial.println("[SERIAL] invalid or overlong command; discarded");
      else if (used) {
        line[used] = 0;
        if (!strcmp(line, "link preview")) {
          refreshSnapshot();
          markaz_link::Packet packet;
          if (markaz_link::serialize(sensorSnapshot, link_runtime::profile, link_runtime::identity,
                                    acoustic_runtime::clockMs(), packet)) {
            Serial.printf("[PREVIEW] %s\n", packet.data);
          } else Serial.println("[PREVIEW] profile/snapshot cannot be serialized");
        } else if (link_runtime::command(line)) {
          // Applied at the next main-loop boundary, outside radio callbacks.
          if (!strcmp(line, "link status") && link_runtime::mode == markaz_link::Mode::Secure) {
            Serial.printf("[LINK] ACTIVE SECURE frequency=%luHz bw=%luHz sf=%u cr=4/%u sync=0x%02x preamble=%u power=%d dBm\n",
              (unsigned long)RF_FREQ_HZ, (unsigned long)RF_BW_HZ, unsigned(RF_SF), unsigned(RF_CR),
              unsigned(RF_SYNC_WORD), unsigned(RF_PREAMBLE), int(RF_POWER_DBM));
          }
        } else if (!strncmp(line, "analog", 6) && (line[6] == ' ' || line[6] == '\t' || line[6] == 0)) {
          analog_runtime::command(line);
        } else if (!acoustic_runtime::command(line)) {
          calibrationCommand(line);
        }
      }
      used = 0; overflow = false;
      break;
    } else if (!overflow) {
      if (c != 0 && used < sizeof(line)-1) line[used++] = c;
      else overflow = true;
    }
  }
  if (!ultrasonicMode) waterLevel.disable();
  syncWater();
}

void doUltrasonicReading() {
  if (!waterSchedule.take(millis())) return;
  const uint64_t start = esp_timer_get_time();
  waterLevel.expire(millis());
  if (!waterLevel.due(millis())) { syncWater(); return; }
  waterLevel.triggeredAt(millis());
  digitalWrite(US_TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(US_TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(US_TRIG_PIN, LOW);
  uint32_t dur = pulseIn(US_ECHO_PIN, HIGH, 30000UL);
  waterLevel.sample(dur, millis());
  syncWater();
  const uint64_t end = esp_timer_get_time();
  waterStamp = {true, end / 1000, 0};
  waterTiming.record(start, end);
}

static void serviceAcquisition() {
  const uint64_t start = esp_timer_get_time();
  checkModeToggle();
  if (ultrasonicMode) doUltrasonicReading();
  else { waterLevel.disable(); waterStamp.sampled = false; }
  refreshSnapshot();
  if (displayTitle == "NODE B - SENSORS" && ultrasonicMode) {
    displayBig = sensorSnapshot.water.valid ? String(sensorSnapshot.water.depthCm, 1) + " cm" : "-- cm";
    displayLine1 = water::name(sensorSnapshot.water.status);
  }
  serviceDisplay();
  static char diagnosticBuffer[1024];
  static size_t diagnosticLength = 0, diagnosticOffset = 0;
  const int room = Serial.availableForWrite();
  if (room > 0 && diagnosticOffset < diagnosticLength) {
    const size_t remaining = diagnosticLength - diagnosticOffset;
    const size_t chunk = remaining < 64 ? remaining : 64;
    if (size_t(room) >= chunk)
      diagnosticOffset += Serial.write(reinterpret_cast<const uint8_t*>(diagnosticBuffer + diagnosticOffset), chunk);
  }
  static acquisition::Schedule diagnostics(acquisition::diagnosticsPeriodMs);
  if (diagnostics.take(millis()) && diagnosticOffset == diagnosticLength) {
    const auto adc = analog_runtime::snapshot();
    const auto mic = acoustic_runtime::details();
    const int first = snprintf(diagnosticBuffer, sizeof(diagnosticBuffer), "[PERF] seq=%lu ages=%llu/%llu/%llu/%llu ms valid=%u/%u/%u/%u heap=%u loop_max_us=%llu radio_max_us=%llu\n",
      (unsigned long)sensorSnapshot.sequence,
      (unsigned long long)sensorSnapshot.waterTime.ageMs, (unsigned long long)sensorSnapshot.rainTime.ageMs,
      (unsigned long long)sensorSnapshot.soilTime.ageMs, (unsigned long long)sensorSnapshot.soundTime.ageMs,
      unsigned(sensorSnapshot.water.valid), unsigned(sensorSnapshot.rain.valid()),
      unsigned(sensorSnapshot.soil.valid()), unsigned(sensorSnapshot.sound.valid()),
      (unsigned)ESP.getFreeHeap(), (unsigned long long)loopTiming.maxDurationUs,
      (unsigned long long)radioTiming.maxDurationUs);
    const size_t firstLength = first > 0 && size_t(first) < sizeof(diagnosticBuffer) ? size_t(first) : 0;
    const int second = snprintf(diagnosticBuffer + firstLength, sizeof(diagnosticBuffer) - firstLength, "[SCHED] US interval=%llu duration=%llu late=%lu missed=%lu ADC intervals=%llu/%llu durations=%llu/%llu late=%lu/%lu missed=%lu/%lu I2S faults=%lu overrun=%lu service=%llu OLED=%llu us\n",
      (unsigned long long)waterTiming.maxIntervalUs, (unsigned long long)waterTiming.maxDurationUs,
      (unsigned long)waterSchedule.maximumDelayMs, (unsigned long)waterSchedule.missed,
      (unsigned long long)adc.rainTiming.maxIntervalUs, (unsigned long long)adc.soilTiming.maxIntervalUs,
      (unsigned long long)adc.rainTiming.maxDurationUs, (unsigned long long)adc.soilTiming.maxDurationUs,
      (unsigned long)adc.rainDelayMs, (unsigned long)adc.soilDelayMs,
      (unsigned long)adc.rainMissed, (unsigned long)adc.soilMissed,
      (unsigned long)mic.failures, (unsigned long)mic.overruns,
      (unsigned long long)serviceTiming.maxDurationUs, (unsigned long long)displayTiming.maxDurationUs);
    const size_t total = firstLength + (second > 0 ? size_t(second) : 0);
    diagnosticLength = total < sizeof(diagnosticBuffer) ? total : sizeof(diagnosticBuffer) - 1;
    diagnosticOffset = 0;
  }
  serviceTiming.record(start, uint64_t(esp_timer_get_time()));
}


static bool initMarkazRadio() {
  const auto& p = link_runtime::profile;
  if (!markaz_link::validSelection(link_runtime::desired, p)) return false;
  SPI.begin(9, 11, 10, 8);
  radio.tcxoVoltage = RadioLibTCXOVoltage_t::Voltage1V8;
  ConfigLoRa_t cfg;
  cfg.frequency = p.frequencyHz;
  cfg.bandwidth = p.bandwidthHz;
  cfg.spreadingFactor = p.sf;
  cfg.codingRate = p.cr;
  cfg.syncWord = p.sync;
  cfg.power = p.txDbm;
  cfg.preambleLength = p.preamble;
  int result = radio.begin(cfg);
  if (result == RADIOLIB_ERR_NONE) result = radio.setDio2AsRfSwitch(true);
  if (result == RADIOLIB_ERR_NONE) result = radio.setCRC(p.crc ? 2 : 0);
  if (result == RADIOLIB_ERR_NONE) result = radio.invertIQ(p.invertIq);
  if (result == RADIOLIB_ERR_NONE) result = radio.explicitHeader();
  if (result == RADIOLIB_ERR_NONE) {
    const uint32_t maxAir = (radio.getTimeOnAir(size_t(255)) + 999) / 1000;
    // Runtime checks actual frame length. Show worst-case estimate for the operator.
    Serial.printf("[MARKAZ] maximum frame air_ms=%lu profile=%08lx\n",
      (unsigned long)maxAir, (unsigned long)p.fingerprint);
  }
  return result == RADIOLIB_ERR_NONE;
}

static void applyLinkSelection() {
  using namespace link_runtime;
  const uint64_t now = acoustic_runtime::clockMs();
  if (changed) {
    if (transmitting) radio.finishTransmit();
    if (radioReady || transmitting) radio.standby();
    transmitting = false;
    radioReady = false;
    mode = markaz_link::validSelection(desired, profile) ? desired.mode : markaz_link::Mode::Unconfigured;
    changed = false;
    nextRadioInit = 0;
    sessionActive = false;
    hsHasInit = hsHasResp = false;
    eraseEphemeral();
    radioPacing = false;
    newIdentity();
    // Retain airtime quiet period across switching away and back.
    show("RAQIB LINK", name(), mode == markaz_link::Mode::Markaz ? "JSON / no auth" : mode == markaz_link::Mode::Secure ? "Encrypted binary" : "No transmissions",
         mode == markaz_link::Mode::Unconfigured ? "Select and confirm" : "Configuring radio");
  }
  if (mode == markaz_link::Mode::Unconfigured || radioReady || now < nextRadioInit) return;
  nextRadioInit = now + 2000;
  if (!markaz_link::validSelection(desired, profile)) return;
  radioReady = mode == markaz_link::Mode::Secure ? initRadio() : initMarkazRadio();
}

static void serviceMarkaz() {
  using namespace link_runtime;
  using namespace markaz_link;
  const uint64_t now = acoustic_runtime::clockMs();
  static float previousDatum = -1;
  static bool previousConfirmed = false;
  if (previousDatum != sensorSnapshot.mountingHeight || previousConfirmed != sensorSnapshot.waterConfirmed) {
    previousDatum = sensorSnapshot.mountingHeight;
    previousConfirmed = sensorSnapshot.waterConfirmed;
    newIdentity();
  }
  if (!radioReady) return;
  if (transmitting) {
    if (digitalRead(DIO1_PIN) == HIGH || now >= txDeadline) {
      const bool done = (radio.getIrqFlags() & RADIOLIB_SX126X_IRQ_TX_DONE) != 0;
      const int result = radio.finishTransmit();
      transmitting = false;
      if (!done || result != RADIOLIB_ERR_NONE) ++gate.errors;
      show("MARKAZ JSON", done && result == RADIOLIB_ERR_NONE ? "TX DONE" : "TX ERROR",
           "No delivery ACK", "seq " + String(identity.nextSequence - 1));
    }
    return;
  }
  if (!gate.due(now)) return;
  if (identity.exhausted) newIdentity();
  refreshSnapshot();
  const uint32_t transitMs = (radio.getTimeOnAir(size_t(255)) + 999) / 1000 + 20;
  if (!serialize(sensorSnapshot, profile, identity, acoustic_runtime::clockMs(), pendingPacket, transitMs)) {
    gate.nextMs = now + profile.intervalMs;
    return;
  }
  estimatedAirMs = (radio.getTimeOnAir(pendingPacket.size) + 999) / 1000;
  if (!gate.budget(profile, estimatedAirMs)) {
    gate.nextMs = now + profile.intervalMs;
    ++gate.errors;
    show("MARKAZ JSON", "TX BLOCKED", "Airtime vs cadence", "Review RF profile");
    return;
  }
  gate.reserve(now, profile, estimatedAirMs, esp_random());
  identity.attempted(pendingPacket.sourceMs); // Failed sends also consume the sequence.
  const uint64_t start = esp_timer_get_time();
  const int result = radio.startTransmit(reinterpret_cast<const uint8_t*>(pendingPacket.data), pendingPacket.size);
  radioTiming.record(start, uint64_t(esp_timer_get_time()));
  if (result == RADIOLIB_ERR_NONE) {
    transmitting = true;
    txDeadline = acoustic_runtime::clockMs() + estimatedAirMs + 500;
    show("MARKAZ JSON", "SENDING", String(pendingPacket.size) + " bytes", "No auth/encryption");
  } else {
    ++gate.errors;
    radio.finishTransmit();
    show("MARKAZ JSON", "TX ERROR", "No immediate retry", String(result));
  }
}

struct LoopObservation {
  uint64_t start = esp_timer_get_time();
  ~LoopObservation() { loopTiming.record(start, uint64_t(esp_timer_get_time())); }
};

static bool beginHandshakeInit() {
  if (hsHasInit) return true;
  if (!randomBytes(hsInitNonce, 8)) return false;
  if (!genEphemeral(hsInitPub)) return false;
  hsHasInit = true;
  return true;
}

static bool attemptHandshake() {
  uint8_t pkt[74];
  pkt[0] = 'H'; pkt[1] = 1;
  memcpy(pkt + 2, hsInitNonce, 8);
  memcpy(pkt + 10, hsInitPub, 32);
  buildProof1(hsInitNonce, hsInitPub, pkt + 42);
  if (radio.transmit(pkt, sizeof(pkt)) != RADIOLIB_ERR_NONE) return false;
  radio.startReceive();
  unsigned long deadline = millis() + 1500;
  while ((int32_t)(millis() - deadline) < 0) {
    if (digitalRead(DIO1_PIN) == HIGH) {
      uint8_t buf[128];
      radio.readData(buf, sizeof(buf));
      if (buf[0] == 'H' && buf[1] == 2 && memcmp(buf + 2, hsInitNonce, 8) == 0) {
        uint8_t expProof[32];
        buildProof2(hsInitNonce, buf + 10, hsInitPub, buf + 18, expProof);
        if (constTimeEq(expProof, buf + 50, 32)) {
          memcpy(hsRespNonce, buf + 10, 8);
          memcpy(hsRespPub, buf + 18, 32);
          hsHasResp = true;
          bool ok = deriveSessionKeys(true);
          hsHasInit = false;
          if (ok) Serial.println("[SEC] session established (initiator, forward-secret)");
          return ok;
        }
        Serial.println("[SEC] bad HAND2 proof dropped");
      }
      radio.startReceive();
    }
    serviceAcquisition();
    if (link_runtime::changed) return false;
    delay(1);
  }
  return false;
}

void loop() {
  LoopObservation observation;
  applyLinkSelection();
  serviceAcquisition();
  if (link_runtime::changed) { delay(1); return; }
  if (link_runtime::mode == markaz_link::Mode::Markaz) {
    serviceMarkaz();
    delay(1);
    return;
  }
  if (link_runtime::mode == markaz_link::Mode::Unconfigured || !link_runtime::radioReady) {
    delay(1);
    return;
  }
  if (radioPacing && uint32_t(millis() - radioIdleSince) < radioIdleDuration) { delay(1); return; }
  radioPacing = false;
  if (!sessionActive) {
    if (!hsHasInit && !beginHandshakeInit()) {
      Serial.println("[SEC] ephemeral keygen failed");
      servicedWait(500);
      return;
    }
    const uint64_t handshakeStart = esp_timer_get_time();
    const bool established = attemptHandshake();
    radioTiming.record(handshakeStart, uint64_t(esp_timer_get_time()));
    if (!established) { paceRadio(); return; }
  }
  if (sessionOk >= 200) {
    sessionActive = false;
    hsHasInit = false;
    consecTimeouts = 0;
    Serial.println("[SEC] session packet limit - rekeying (new ephemeral DH)");
    return;
  }
  seq++;
  sentTotal++;
  winSent++;

  // Encrypted ping (81 bytes): header9 + ciphertext56 + tag16
  // plain: seq4 lastRtt2 rttAvg2 rttMin2 rttMax2 sent4 ok4 lost4 rssiDown10_i16 snrDown10_i16
  //        usStatus1 usValid1 distCm10_i32 depthCm10_i32 echoUs4
  //        rainRaw2 rainPct2 soilRaw2 soilPct2 sensFlags1 reserved1
  unsigned long t0 = millis();
  refreshSnapshot();
  uint8_t plain[56];
  putU32LE(plain, seq);
  putU16LE(plain + 4, lastRttMs > 65535 ? 65535 : (uint16_t)lastRttMs);
  uint16_t rttAvg16 = okTotal ? (uint16_t)(cumRttSumMs / okTotal > 65535 ? 65535 : cumRttSumMs / okTotal) : 0;
  putU16LE(plain + 6, rttAvg16);
  putU16LE(plain + 8, cumRttMin);
  putU16LE(plain + 10, cumRttMax);
  putU32LE(plain + 12, sentTotal);
  putU32LE(plain + 16, okTotal);
  putU32LE(plain + 20, lostTotal);
  putU16LE(plain + 24, (uint16_t)(int16_t)lroundf(lastRssiDown * 10));
  putU16LE(plain + 26, (uint16_t)(int16_t)lroundf(lastSnrDown * 10));
  plain[28] = usStatus;
  plain[29] = usValid ? 1 : 0;
  putU32LE(plain + 30, (uint32_t)(usEchoUs ? (int32_t)lroundf(usDistanceCm * 10) : -1));
  putU32LE(plain + 34, (uint32_t)(usValid ? (int32_t)lroundf(usWaterDepthCm * 10) : -1));
  putU32LE(plain + 38, usEchoUs);
  const auto& analog = sensorSnapshot;
  const auto rainRaw = analog.rain.raw;
  const auto rainPct = analog.rain.percent;
  const auto soilRaw = analog.soil.raw;
  const auto soilPct = analog.soil.percent;
  const uint8_t sensFlags = (analog.rain.valid() ? 0x01 : 0) | (analog.soil.valid() ? 0x02 : 0);
  putU16LE(plain + 42, rainRaw);
  putU16LE(plain + 44, rainPct);
  putU16LE(plain + 46, soilRaw);
  putU16LE(plain + 48, soilPct);
  plain[50] = sensFlags;
  plain[51] = 0;
  const auto& mic = sensorSnapshot.sound;
  const int16_t micDb10 = acoustic::db10(mic);
  const uint16_t micPeakPct = acoustic::peakPercent(mic);
  putU16LE(plain + 52, (uint16_t)micDb10);
  putU16LE(plain + 54, micPeakPct);
  uint8_t ping[81];
  size_t pingLen = 0;
  int enc = encryptPacket(&txGcm, 'P', txCounter++, plain, sizeof(plain),
                          ping, sizeof(ping), &pingLen);
  const uint64_t transmitStart = esp_timer_get_time();
  int state = (enc == 0) ? radio.transmit(ping, pingLen) : -999;
  radioTiming.record(transmitStart, uint64_t(esp_timer_get_time()));
  unsigned long txDone = millis();
  if (state != RADIOLIB_ERR_NONE) {
    Serial.printf("[B] seq=%lu TX ERROR code=%d\n",
                  (unsigned long)seq, state);
    show("NODE B - SENDER", "TX ERR", "seq=" + String(seq), "code=" + String(state));
    winLost++; lostTotal++;
    paceRadio();
    return;
  }

  // Expected airtime for ping+pong at current settings - timeout scales
  // automatically if you change SF/BW.
  float toaPing = radio.getTimeOnAir(pingLen);
  float toaPong = radio.getTimeOnAir((size_t)33);  // encrypted pong length
  unsigned long timeoutMs = (unsigned long)((toaPing + toaPong) / 1000.0f) + 300;  // getTimeOnAir returns microseconds!
  if (timeoutMs < 800) timeoutMs = 800;

  radio.startReceive();
  bool gotPong = false;
  unsigned long rtt = 0;
  float rssiUp = 0, snrUp = 0, rssiDown = 0, snrDown = 0;

  while (millis() - txDone < timeoutMs) {
    if (digitalRead(DIO1_PIN) == HIGH) {
      uint8_t buf[48];
      int s = radio.readData(buf, sizeof(buf));
      if ((s == RADIOLIB_ERR_NONE || s == 33) && buf[0] == 'Q') {
        // Measure THIS packet (pong) first - TX will overwrite registers
        rssiDown = radio.getRSSI();
        snrDown  = radio.getSNR();

        uint8_t plain[8];
        int dret = decryptPacket(&rxGcm, buf, 33, 'Q', plain, sizeof(plain));
        if (dret != 0) Serial.printf("[DBG A] pong decrypt fail dret=%d s=%d ctr=%llu\n", dret, s, (unsigned long long)getU64LE(buf + 1));
        if (dret == 0) {
          uint32_t pSeq = getU32LE(plain);
          int rssi10 = getI16LE(plain + 4);
          int snr10  = getI16LE(plain + 6);
        if (pSeq == seq) {
          rssiUp = rssi10 / 10.0f;
          snrUp  = snr10 / 10.0f;
          gotPong = true;
          rtt = millis() - t0;
          break;
        }
        staleTotal++;  // late/duplicate/other packet - keep waiting
        }
      }
      radio.startReceive();
    }
    serviceAcquisition();
    delay(1);
  }

  if (gotPong) {
    lastRttMs = rtt;
    lastRssiDown = rssiDown;
    lastSnrDown = snrDown;
    cumRttSumMs += rtt;
    if (cumRttMin == 0 || rtt < cumRttMin) cumRttMin = rtt;
    if (rtt > cumRttMax) cumRttMax = rtt;
    sessionOk++;
    consecTimeouts = 0;
    okTotal++; winOk++;
    rttSum += rtt;
    if (rtt < rttMin) rttMin = rtt;
    if (rtt > rttMax) rttMax = rtt;
    rssiUpSum += rssiUp;  rssiDownSum += rssiDown;
    snrUpSum  += snrUp;   snrDownSum  += snrDown;

    float lossPct = sentTotal ? 100.0f * lostTotal / sentTotal : 0;
    Serial.printf("[B] seq=%lu RTT=%lums (1-way~%lums) "
                  "RSSI up=%.1f SNR up=%.1f | RSSI down=%.1f SNR down=%.1f dBm/dB | loss=%.1f%%\n",
                  (unsigned long)seq, rtt, rtt / 2,
                  rssiUp, snrUp, rssiDown, snrDown, lossPct);

    if (ultrasonicMode) {
      show("NODE B - SENSORS",
           usValid ? String(usWaterDepthCm, 1) + " cm" : "-- cm",
           water::name(usStatus),
           "RTT " + String(rtt) + "ms loss " + String(lossPct, 1) + "%");
    } else {
      show("NODE B - SENDER",
           String(rtt) + " ms",
           "US DISABLED",
           "loss " + String(lossPct, 1) + "% 1way" + String(rtt / 2) + "ms");
    }
  } else {
    lostTotal++; winLost++;
    consecTimeouts++;
    if (consecTimeouts >= 10 && sessionActive) {
      sessionActive = false;
      hsHasInit = false;
      consecTimeouts = 0;
      Serial.println("[SEC] session lost (10 timeouts) - forcing rehandshake");
    }
    Serial.printf("[B] seq=%lu TIMEOUT (no pong in %lums) totalLost=%lu stale=%lu\n",
                  (unsigned long)seq, timeoutMs,
                  (unsigned long)lostTotal, (unsigned long)staleTotal);
    if (ultrasonicMode) {
      show("NODE B - SENSORS",
           usValid ? String(usWaterDepthCm, 1) + " cm" : "-- cm",
           water::name(usStatus),
           "waiting for Node B");
    } else {
      show("NODE B - SENDER", "NO REPLY",
           "US DISABLED",
           "lost=" + String(lostTotal));
    }
  }

  if (winSent >= SUMMARY_EVERY) {
    printSummary();
    resetWindow();
  }
  paceRadio();
}
