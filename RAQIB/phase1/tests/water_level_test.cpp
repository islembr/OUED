#include "water_level.h"
#include <assert.h>
#include <stdio.h>
#include <limits>
using namespace water;
static uint32_t t = 0;
static Reading cm(Acquisition& a, float v) {
  t += 250;
  return a.sample(uint32_t(lroundf(v * 58.2f)), t);
}
static void prime(Acquisition& a, float v) { cm(a,v); cm(a,v); cm(a,v); }
int main() {
  Acquisition a;
  prime(a,100);
  assert(!a.reading.valid && a.reading.status == Uncalibrated && a.reading.depthCm == -1);
  assert(!a.setHeight(0) && !a.setHeight(401));
  assert(!a.setHeight(std::numeric_limits<float>::quiet_NaN()));
  assert(!a.setHeight(std::numeric_limits<float>::infinity()));
  assert(a.setHeight(100));
  assert(!cm(a,100).valid && !cm(a,100).valid);
  assert(cm(a,100).valid && a.reading.status == Empty && a.reading.depthCm == 0);
  prime(a,110); assert(a.reading.valid && a.reading.depthCm == 0);
  prime(a,80); assert(a.reading.valid && fabsf(a.reading.depthCm-20)<0.03f);
  a.reset(); cm(a,79); cm(a,81);
  assert(cm(a,80).valid && fabsf(a.reading.filteredCm-80)<0.03f);
  // Gradual rise remains valid; median trails one echo.
  a.reset(); prime(a,99);
  for (int v=98; v>=80; --v) assert(cm(a,float(v)).valid);
  assert(fabsf(a.reading.depthCm-19)<0.03f);
  // Rapid sustained rise must not be locked out by a flatness gate.
  a.reset(); cm(a,100); cm(a,80);
  assert(cm(a,60).valid && fabsf(a.reading.depthCm-20)<0.03f);
  assert(cm(a,40).valid && fabsf(a.reading.depthCm-40)<0.03f);
  // Abrupt sustained step is confirmed after three echoes at the new level.
  prime(a,100);
  assert(!cm(a,50).valid); assert(!cm(a,50).valid);
  assert(cm(a,50).valid && fabsf(a.reading.depthCm-50)<0.03f);
  // Isolated in-range echo cannot publish a false flood depth.
  prime(a,100);
  assert(!cm(a,20).valid && a.reading.status == Unreliable);
  assert(a.reading.rawCm > 19 && a.reading.depthCm == -1);
  cm(a,100); cm(a,100); assert(cm(a,100).valid && a.reading.depthCm == 0);
  // Timeout disconnect invalidates and clears previous filter samples.
  assert(!a.sample(0,t+=250).valid && a.reading.status == NoEcho);
  assert(a.reading.rawCm == -1 && a.reading.depthCm == -1);
  assert(!cm(a,70).valid && !cm(a,70).valid);
  assert(cm(a,70).valid && fabsf(a.reading.depthCm-30)<0.03f);
  // Both ends of range; raw echo survives diagnostic rejection.
  assert(!cm(a,1).valid && a.reading.status == OutOfRange);
  assert(a.reading.rawCm > 0 && a.reading.echoUs > 0);
  assert(!cm(a,450).valid && a.reading.status == OutOfRange);
  a.sample(117,t+=250); a.sample(117,t+=250);
  assert(a.sample(117,t+=250).valid);
  a.sample(23280,t+=250); a.sample(23280,t+=250);
  assert(a.sample(23280,t+=250).valid);
  a.expire(t+3001); assert(!a.reading.valid && a.reading.status == Unreliable);
  assert(!a.sample(5820,t+=3100).valid);
  a.disable(); assert(!a.reading.valid && a.reading.status == Disabled);
  assert(!cm(a,100).valid);
  a.clearHeight(); assert(a.reading.status == Uncalibrated);
  // Trigger spacing and unsigned millis rollover.
  Acquisition timing;
  assert(timing.due(0)); timing.triggeredAt(0);
  assert(!timing.due(64) && timing.due(65));
  timing.triggeredAt(0xfffffff0UL);
  assert(!timing.due(0x20) && timing.due(0x31));
  // Confirmed record serialization, reboot restoration, legacy/corrupt rejection.
  Calibration r = calibration(123.5f), restored;
  memcpy(&restored,&r,sizeof(r));
  assert(confirmed(restored));
  Acquisition rebooted; assert(rebooted.setHeight(restored.height));
  prime(rebooted,100); assert(rebooted.reading.valid && fabsf(rebooted.reading.depthCm-23.5f)<0.03f);
  restored.schema=0; assert(!confirmed(restored));
  restored=r; restored.check^=1; assert(!confirmed(restored));
  restored=calibration(401); assert(!confirmed(restored));
  Config narrow; narrow.maxCm=200; Acquisition limited(narrow);
  assert(!limited.setHeight(250)); limited.setHeight(100);
  assert(!cm(limited,201).valid && limited.reading.status == OutOfRange);
  puts("PASS: acquisition scenarios, calibration records, timing and recovery");
}
