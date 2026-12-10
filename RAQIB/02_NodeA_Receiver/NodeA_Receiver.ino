// =====================================================================
//  NODE A - RECEIVER  (LoRa connection-strength + latency tester)
//
//  Waits for Node A's ping, immediately replies with a pong that
//  carries the RSSI/SNR measured on A's packet. Node A uses the
//  reply to compute round-trip latency and reports loss %.
//
//  Node B measures/logs, for every ping:
//    * RSSI / SNR / frequency error of A's packet (A -> B direction)
//    * turnaround time - how fast B answers after receiving
//    * estimated missed pings from gaps in A's sequence number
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
#define LINK_TIMEOUT_MS 3000UL        // no ping for this long -> "NO SIGNAL"
#define SUMMARY_EVERY   20            // print a SUMMARY line every N pings
#define DIO1_PIN        14
#define BUTTON_PIN      0
// Ultrasonic on Node B: VCC->3V3 (or 5V+divider on ECHO), TRIG->GPIO4, ECHO->GPIO5
#define US_TRIG_PIN     4
#define US_ECHO_PIN     5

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

// Optional external display/serial device on GPIO4 TX @ 9600 (kept from
// the original Node B code). Safe to remove if you don't use it.
HardwareSerial DisplaySerial(1);

// -------------------- Statistics --------------------------------------
static uint32_t rxTotal     = 0;
static uint32_t missedTotal = 0;   // estimated from seq gaps
static uint32_t lastSeq     = 0;
static bool     haveSeq     = false;
static unsigned long lastPingMs = 0;
static bool     linkUp      = false;
static bool     ultrasonicMode = false;
static int      lastButtonStateB = HIGH;
static unsigned long lastUsMsB = 0;

// window stats (reset after every SUMMARY line)
static uint32_t winRx      = 0;
static uint32_t winMissed  = 0;
static float    rssiSum    = 0, rssiMin = 1e9, rssiMax = -1e9;
static float    snrSum     = 0;
static float    turnSum    = 0, turnMax = 0;

static void resetWindow() {
  winRx = 0; winMissed = 0;
  rssiSum = snrSum = turnSum = turnMax = 0;
  rssiMin = 1e9; rssiMax = -1e9;
}

// -------------------- OLED --------------------------------------------
void show(const String &big, const String &line1, const String &line2) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("NODE A - RECEIVER");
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
}

// -------------------- Radio init (retries, never freezes) -------
// Phase 1 status extension; binary offsets and authenticated packet remain unchanged.
static const char* waterStatus(uint8_t s) {
  switch (s) {
    case 0: return "DISABLED";
    case 1: return "NO ECHO";
    case 2: return "VALID EMPTY";
    case 3: return "VALID WATER";
    case 4: return "UNCALIBRATED";
    case 5: return "OUT OF RANGE";
    default: return "SAMPLES UNRELIABLE";
  }
}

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
    Serial.printf("[A] LoRa init failed, code=%d, retrying...\n", state);
    show("ERROR", "LoRa init failed", "code=" + String(state));
    return false;
  }
  radio.setDio2AsRfSwitch(true);
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== NODE A (RECEIVER) - LoRa range/latency tester ===");
  if (!initCrypto()) {
    Serial.println("[A] AES-GCM init FAILED");
    while (true) delay(1000);
  }
  Serial.println("[A] X25519 session crypto ready (PSK-auth, software only)");

  // DisplaySerial disabled: GPIO4 repurposed for ultrasonic TRIG

  pinMode(DIO1_PIN, INPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(US_TRIG_PIN, OUTPUT);
  digitalWrite(US_TRIG_PIN, LOW);
  pinMode(US_ECHO_PIN, INPUT);
  pinMode(36, OUTPUT);
  digitalWrite(36, LOW);        // OLED power, active LOW on this board
  delay(100);

  Wire.begin(17, 18);
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C, true, false);
  show("INIT", "Starting LoRa...", "");

  while (!initRadio()) delay(2000);

  show("-- ms", "Waiting for Node A", "");
  Serial.println("[A] LoRa ready. Waiting for pings...");
  radio.startReceive();
}

void printSummary() {
  Serial.printf("SUMMARY-A rx=%lu missedEst=%lu",
                (unsigned long)winRx, (unsigned long)winMissed);
  if (winRx > 0) {
    float lossPct = (winRx + winMissed)
                    ? 100.0f * winMissed / (winRx + winMissed) : 0;
    Serial.printf(" lossEst=%.1f%% | RSSI avg=%.1f min=%.1f max=%.1f dBm"
                  " | SNR avg=%.1f dB | turnaround avg=%.0f max=%.0fms",
                  lossPct, rssiSum / winRx, rssiMin, rssiMax,
                  snrSum / winRx, turnSum / winRx, turnMax);
  }
  Serial.println();
}

static void handleHandshake1(const uint8_t *buf) {
  uint8_t expProof[32];
  buildProof1(buf + 2, buf + 10, expProof);
  if (!constTimeEq(expProof, buf + 42, 32)) {
    Serial.println("[SEC] bad HAND1 proof dropped");
    return;
  }
  bool same = hsHasInit && memcmp(buf + 2, hsInitNonce, 8) == 0 &&
              memcmp(buf + 10, hsInitPub, 32) == 0;
  if (!same) {
    memcpy(hsInitNonce, buf + 2, 8);
    memcpy(hsInitPub, buf + 10, 32);
    hsHasInit = true;
    if (!genEphemeral(hsRespPub)) { Serial.println("[SEC] ephemeral keygen failed"); return; }
    if (!randomBytes(hsRespNonce, 8)) { eraseEphemeral(); return; }
    hsHasResp = true;
    if (!deriveSessionKeys(false)) { Serial.println("[SEC] session derive failed"); return; }
    Serial.println("[SEC] session established (responder, forward-secret)");
  }
  uint8_t pkt[82];
  pkt[0] = 'H'; pkt[1] = 2;
  memcpy(pkt + 2, hsInitNonce, 8);
  memcpy(pkt + 10, hsRespNonce, 8);
  memcpy(pkt + 18, hsRespPub, 32);
  buildProof2(hsInitNonce, hsRespNonce, hsInitPub, hsRespPub, pkt + 50);
  int st = radio.transmit(pkt, sizeof(pkt));
  Serial.printf("[SEC] HAND2 sent state=%d\n", st);
}

static void checkModeToggleB() {
  int bs = digitalRead(BUTTON_PIN);
  if (bs == LOW && lastButtonStateB == HIGH) {
    delay(30);
    if (digitalRead(BUTTON_PIN) == LOW) {
      ultrasonicMode = !ultrasonicMode;
      Serial.printf("[MODE] button -> %s\n", ultrasonicMode ? "ULTRASONIC" : "LORA");
    }
  }
  lastButtonStateB = bs;
  if (Serial.available() > 0) {
    char c = Serial.read();
    if (c == 'u' || c == 'U') {
      ultrasonicMode = !ultrasonicMode;
      Serial.printf("[MODE] serial 'u' -> %s\n", ultrasonicMode ? "ULTRASONIC" : "LORA");
      while (Serial.available() > 0) Serial.read();
    }
  }
}

static void doUltrasonicReadingB() {
  digitalWrite(US_TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(US_TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(US_TRIG_PIN, LOW);
  unsigned long dur = pulseIn(US_ECHO_PIN, HIGH, 30000UL);
  if (dur == 0) {
    Serial.println("[US] no echo (check VCC/TRIG/ECHO wiring)");
    show("NO ECHO", "ULTRASONIC", "check wiring");
  } else {
    float cm = dur / 58.2f;
    Serial.printf("[US] distance=%.1f cm (echo=%lu us)\n", cm, dur);
    show(String(cm, 1) + " cm", "ULTRASONIC", "echo " + String(dur) + " us");
  }
}

void loop() {
  checkModeToggleB();
  if (ultrasonicMode && millis() - lastUsMsB >= 250) {
    lastUsMsB = millis();
    doUltrasonicReadingB();
  }
  // ---- Link supervision: report loss/restore once, not every loop ----
  if (linkUp && millis() - lastPingMs > LINK_TIMEOUT_MS) {
    linkUp = false;
    Serial.println("[A] LINK LOST - no ping received");
    show("-- ms", "NO SIGNAL", "missedEst=" + String(missedTotal));
  }

  // ---- Incoming ping? -------------------------------------------------
  if (digitalRead(DIO1_PIN) == HIGH) {
    unsigned long tRxPin = millis();
    uint8_t buf[128];
    int state = radio.readData(buf, sizeof(buf));

    if (buf[0] == 'H' && buf[1] == 1) {
      handleHandshake1(buf);
    } else if ((state == RADIOLIB_ERR_NONE || state == 81) && buf[0] == 'P') {
      // Capture signal quality NOW - the reply TX overwrites it.
      float rssi    = radio.getRSSI();
      float snr     = radio.getSNR();
      float freqErr = radio.getFrequencyError();

      uint8_t plain[56];
      int dret = decryptPacket(&rxGcm, buf, 81, 'P', plain, sizeof(plain));
      if (dret != 0) Serial.printf("[DBG B] ping decrypt fail dret=%d state=%d ctr=%llu\n", dret, state, (unsigned long long)getU64LE(buf + 1));
      uint32_t pSeq = 0;
      unsigned long pRtt = 0;
      uint16_t aRttAvg = 0, aRttMin = 0, aRttMax = 0;
      uint32_t aSent = 0, aOk = 0, aLost = 0;
      int aRssiDown10 = 0, aSnrDown10 = 0;
      uint8_t usSt = 0, usVal = 0;
      int32_t usDist10 = -1, usDepth10 = -1;
      uint32_t usEcho = 0;
      uint16_t rainRaw = 0, rainPct = 0, soilRaw = 0, soilPct = 0;
      uint8_t sensFlags = 0;
      int16_t micDb10 = INT16_MIN;
      uint16_t micPeakPct = UINT16_MAX;
      if (dret == 0) {
        pSeq = getU32LE(plain);
        pRtt = getU16LE(plain + 4);
        aRttAvg = getU16LE(plain + 6);
        aRttMin = getU16LE(plain + 8);
        aRttMax = getU16LE(plain + 10);
        aSent = getU32LE(plain + 12);
        aOk = getU32LE(plain + 16);
        aLost = getU32LE(plain + 20);
        aRssiDown10 = getI16LE(plain + 24);
        aSnrDown10 = getI16LE(plain + 26);
        usSt = plain[28];
        usVal = plain[29];
        usDist10 = getI32LE(plain + 30);
        usDepth10 = getI32LE(plain + 34);
        usEcho = getU32LE(plain + 38);
        rainRaw = getU16LE(plain + 42);
        rainPct = getU16LE(plain + 44);
        soilRaw = getU16LE(plain + 46);
        soilPct = getU16LE(plain + 48);
        sensFlags = plain[50];
        micDb10 = getI16LE(plain + 52);
        micPeakPct = getU16LE(plain + 54);
      }
      // Fail closed if status/valid/depth disagree; retain raw distance/echo diagnostics.
      usVal = usVal == 1 && (usSt == 2 || usSt == 3) && usDepth10 >= 0;
      if (!usVal) usDepth10 = -1;
      // Sensor flags retain the original bit positions. Refuse inconsistent payloads.
      const bool rainValid = (sensFlags & 0x01) && rainRaw <= 4095 && rainPct <= 100;
      const bool soilValid = (sensFlags & 0x02) && soilRaw <= 4095 && soilPct <= 100;
      if (!rainValid) { sensFlags &= ~0x01; rainPct = UINT16_MAX; }
      if (!soilValid) { sensFlags &= ~0x02; soilPct = UINT16_MAX; }
      const bool micValid = micDb10 >= -1200 && micDb10 <= 0 && micPeakPct <= 100;
      if (!micValid) { micDb10 = INT16_MIN; micPeakPct = UINT16_MAX; }
      if (dret == 0) {  // authenticated ping, fields parsed above
        // Estimate pings A sent that never reached us (gaps in seq).
        // If seq went backwards, A rebooted - resync instead of counting.
        uint32_t gap = 0;
        if (haveSeq && pSeq > lastSeq) gap = (uint32_t)(pSeq - lastSeq - 1);
        if (gap > 0) { missedTotal += gap; winMissed += gap; }
        lastSeq = (uint32_t)pSeq;
        haveSeq = true;

        rxTotal++; winRx++;
        lastPingMs = millis();
        if (!linkUp) {
          linkUp = true;
          Serial.println("[A] LINK UP");
        }

        rssiSum += rssi; snrSum += snr;
        if (rssi < rssiMin) rssiMin = rssi;
        if (rssi > rssiMax) rssiMax = rssi;

        // Encrypted pong (33 bytes): header 'Q'+counter(9B AAD) + ciphertext(seq+rssi+snr,8B) + tag(16B)
        uint8_t pongPlain[8];
        putU32LE(pongPlain, pSeq);
        putU16LE(pongPlain + 4, (uint16_t)(int16_t)lroundf(rssi * 10));
        putU16LE(pongPlain + 6, (uint16_t)(int16_t)lroundf(snr * 10));
        uint8_t pong[33];
        size_t pongLen = 0;
        int txState = (encryptPacket(&txGcm, 'Q', txCounter++, pongPlain,
                                     sizeof(pongPlain), pong, sizeof(pong),
                                     &pongLen) == 0)
                      ? radio.transmit(pong, pongLen) : -999;
        float turnaround = (float)(millis() - tRxPin);
        // Note: turnaround includes blocking TX setup only up to return;
        // the true over-air time is measured by A as part of RTT.
        turnSum += turnaround;
        if (turnaround > turnMax) turnMax = turnaround;

        float lossPct = (rxTotal + missedTotal)
                        ? 100.0f * missedTotal / (rxTotal + missedTotal) : 0;
        Serial.printf("[A] seq=%lu RSSI=%.1f dBm SNR=%.1f dB FreqErr=%.0fHz "
                      "turn=%.0fms RTTreported=%lums tx=%s | rx=%lu missedEst=%lu lossEst=%.1f%%\n",
                      pSeq, rssi, snr, freqErr, turnaround, pRtt,
                      txState == RADIOLIB_ERR_NONE ? "ok" : "ERR",
                      (unsigned long)rxTotal, (unsigned long)missedTotal, lossPct);

        // Machine-readable stats line for the PC dashboard (USB serial)
        Serial.printf("STAT seq=%lu rtt=%lu rtt_avg=%u rtt_min=%u rtt_max=%u "
                      "a_sent=%lu a_ok=%lu a_lost=%lu "
                      "rssi_up=%.1f snr_up=%.1f rssi_down=%.1f snr_down=%.1f "
                      "turn=%.0f b_rx=%lu b_missed=%lu b_loss=%.1f "
                      "us_status=%u us_valid=%u us_dist_cm=%.1f us_depth_cm=%.1f us_echo_us=%lu "
                      "rain_raw=%u rain_pct=%u soil_raw=%u soil_pct=%u sens_flags=%u "
                      "mic_valid=%u mic_db=%.1f mic_peak=%u\n",
                      (unsigned long)pSeq, pRtt, aRttAvg, aRttMin, aRttMax,
                      (unsigned long)aSent, (unsigned long)aOk, (unsigned long)aLost,
                      rssi, snr, aRssiDown10 / 10.0, aSnrDown10 / 10.0,
                      turnaround, (unsigned long)rxTotal,
                      (unsigned long)missedTotal, lossPct,
                      usSt, usVal, usDist10 / 10.0, usDepth10 / 10.0,
                      (unsigned long)usEcho,
                      rainRaw, rainPct, soilRaw, soilPct, sensFlags,
                      unsigned(micValid), micDb10 / 10.0, micPeakPct);

        // (external DisplaySerial on GPIO4 disabled - GPIO4 is ultrasonic TRIG)

        // Big number = latency (RTT measured by A, reported in the ping).
        // B cannot measure RTT itself - its clock is not synced with A's.
        if (ultrasonicMode) {
          // keep local ultrasonic display; skip telemetry OLED update this ping
        } else {
          const float depth = usDepth10 / 10.0f;
          int page = (millis() / 4000) % 4;  // rotate WATER -> RAIN -> SOIL -> MIC every 4s
          if (page == 0) {
            show(usVal ? String(depth, 1) + " cm" : "-- cm",
                 waterStatus(usSt),
                 "RTT " + String(pRtt) + "ms seq=" + String(pSeq));
          } else if (page == 1) {
            show(rainValid ? String(rainPct) + "%" : "--", "RAIN WETNESS",
                 rainRaw <= 4095 ? "raw " + String(rainRaw) : "raw unavailable");
          } else if (page == 2) {
            show(soilValid ? String(soilPct) + "%" : "--", "REL SOIL MOISTURE",
                 soilRaw <= 4095 ? "raw " + String(soilRaw) : "raw unavailable");
          } else {
            show(micValid ? String(micDb10 / 10.0, 1) : "--", "SOUND LEVEL dBFS",
                 micValid ? "peak " + String(micPeakPct) + "%" : "unavailable");
          }
        }

        if (winRx >= SUMMARY_EVERY) {
          printSummary();
          resetWindow();
        }
      } else if (buf[0] == 'P') {
        Serial.printf("[DBG B] ping state reject state=%d buf0=%02X\n", state, buf[0]);
      }
    }
    radio.startReceive();
  }

  delay(1);
}
