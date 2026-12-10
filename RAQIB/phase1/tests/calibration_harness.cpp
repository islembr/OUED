// Host stand-ins exercise the actual sender load/command/sync functions.
// These simulate Preferences; they do not establish ESP32 flash behaviour.
#include "water_level.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <stdarg.h>
static uint32_t clockMs = 0;
static uint32_t millis() { return clockMs; }
struct SerialMock {
  void println(const char*) {}
  void printf(const char*, ...) {}
} Serial;
static bool ultrasonicMode = true;
static unsigned char stored[64] = {};
static size_t storedSize = 0;
static bool failWrite = false;
class Preferences {
 public:
  bool begin(const char* ns, bool) { assert(!strcmp(ns,"raqib_us")); return true; }
  void end() {}
  size_t getBytesLength(const char* key) { assert(!strcmp(key,"cal_v1")); return storedSize; }
  size_t getBytes(const char*, void* out, size_t len) {
    if (len != storedSize) return 0;
    memcpy(out,stored,len); return len;
  }
  size_t putBytes(const char*, const void* in, size_t len) {
    if (failWrite) return 0;
    memcpy(stored,in,len); storedSize=len; return len;
  }
};
// RUNNER_INSERT_SENDER_FUNCTIONS
int main() {
  loadCalibration();
  assert(!waterLevel.calibrated() && usStatus == water::Uncalibrated);
  calibrationCommand("b"); assert(!waterLevel.calibrated());
  calibrationCommand("confirm"); assert(!waterLevel.calibrated());
  const char* bad[] = {"mount 0","mount -2","mount 401","mount nan","mount inf","mount 100junk"};
  for (auto cmd : bad) {
    calibrationCommand(cmd); calibrationCommand("confirm");
    assert(!waterLevel.calibrated() && storedSize == 0);
  }
  calibrationCommand("mount 120.5"); assert(!waterLevel.calibrated() && storedSize == 0);
  calibrationCommand("confirm");
  assert(waterLevel.calibrated() && waterLevel.mountingHeight() == 120.5f);
  assert(!usValid && usStatus == water::Unreliable);
  waterLevel = water::Acquisition(); loadCalibration();
  assert(waterLevel.calibrated() && waterLevel.mountingHeight() == 120.5f && !usValid);
  // Unconfirmed proposals and invalid proposals cannot replace confirmed storage.
  calibrationCommand("mount 150");
  waterLevel = water::Acquisition(); pendingHeight = -1; loadCalibration();
  assert(waterLevel.mountingHeight() == 120.5f);
  calibrationCommand("mount 200"); clockMs += 60001; calibrationCommand("confirm");
  assert(waterLevel.mountingHeight() == 120.5f);
  calibrationCommand("mount 200"); calibrationCommand("mount nope"); calibrationCommand("confirm");
  assert(waterLevel.mountingHeight() == 120.5f);
  failWrite=true; calibrationCommand("mount 200"); calibrationCommand("confirm");
  assert(!waterLevel.calibrated() && !usValid);
  failWrite=false; stored[0]^=1; loadCalibration(); assert(!waterLevel.calibrated());
  storedSize=4; loadCalibration(); assert(!waterLevel.calibrated());
  calibrationCommand("mount 100"); calibrationCommand("confirm");
  calibrationCommand("u"); assert(usStatus == water::Disabled && !usValid);
  calibrationCommand("u"); assert(usStatus == water::Unreliable && !usValid);
  puts("PASS: actual sender calibration commands and simulated Preferences/reboot");
}
