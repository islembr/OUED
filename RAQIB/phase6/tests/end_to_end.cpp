#define __USE_MINGW_ANSI_STDIO 1
#include <algorithm>
#include <cmath>
using std::isfinite;
namespace std { template<class T> const T& clamp(const T& v,const T& lo,const T& hi) {return v<lo?lo:hi<v?hi:v;} }
#include "markaz_telemetry.h"
#include "input.h"
#include "snapshot.h"
#include "haris_protocol.h"
#include <assert.h>
#include <string>

// Synthetic offline scenario only. This does not alter RAQIB's locked profile.
markaz_link::Profile testProfile() {
  markaz_link::Profile p;p.receiverEnabled=true;p.frequencyHz=868000000;
  p.soil=p.rain=markaz_link::Unit::Percent;p.water=markaz_link::Unit::DepthCm;p.sound=markaz_link::Unit::Dbfs;
  p.intervalMs=30000;p.staleMs=180000;p.fingerprint=9;return p;
}
oued::Settings testSettings() {
  oued::Settings c;c.soil=c.rain=oued::Unit::Percent;c.water=oued::Unit::DepthCm;c.sound=oued::Unit::Dbfs;
  c.rainDry=0;c.rainWet=100;c.soundQuiet=-80;c.soundStrong=-20;
  c.warning=20;c.high=30;c.urgent=40;c.overflow=50;c.staleMs=180000;return c;
}
acquisition::Snapshot sample(uint64_t now,double depth,double wet=0) {
  acquisition::Snapshot s;s.waterConfirmed=s.rainConfirmed=s.soilConfirmed=true;s.mountingHeight=100;
  s.water.valid=true;s.water.depthCm=depth;s.water.filteredCm=100-depth;s.water.historyAgeMs=200;
  s.rain.quality=s.soil.quality=analog_sensor::Quality::Valid;s.rain.percent=uint16_t(wet);s.soil.percent=65;
  s.rain.filtered=2000;s.soil.filtered=1500;s.rain.historyAgeMs=400;s.soil.historyAgeMs=1000;
  s.sound.quality=acoustic::Quality::Valid;s.sound.dbfs=-40;s.sound.rms=.01;
  s.waterTime=s.rainTime=s.soilTime=s.soundTime={true,now,0};return s;
}
static uint64_t virtualNow=10000;
namespace config {
constexpr bool HARIS_ENABLED=true,TEST_MODE=false;
constexpr uint32_t HARIS_HEARTBEAT_MS=60000;
static uint8_t HARIS_KEY[32]{}; // synthetic test-only key, never printed
}
static oued::Settings settings=testSettings();
static oued::Engine brain(settings);
static oued::HarisInfo harisInfo;
static bool radioReady=true,statusSent=false,lastSentFresh=false,lastSentHeld=false,radioInterrupt=false;
static char harisNonce[17]="0123456789abcdef",sentNonce[17]{};
static uint64_t harisHelloAt=10000,nextStatusTx=0,nextTx=0,lastRadioRx=0;
static uint32_t bootId=1,commandSequence=0;
static oued::Status lastSentStatus=oued::UNKNOWN;
static bool radioFailure=false;
static std::string lastFrame;
static unsigned frames=0;
uint64_t nowMs(){return virtualNow;}
uint32_t esp_random(){return 17;}
struct SilentSerial {template<class... A> void printf(const char*,A...) {}} Serial;
bool sendRadio(const char* data,size_t n) {
  nextTx=virtualNow+30000; // simulated occupancy guard; physical airtime not asserted
  if(radioFailure)return false;
  lastFrame.assign(data,n);++frames;return true;
}
// Verbatim function extracted from protected firmware/src/main.cpp by runner.
#include "send_haris.inc"

struct Pipeline {
  markaz_link::Profile profile=testProfile();markaz_link::Identity id;
  oued::Engine engine{testSettings()};oued::SourceGuard guard;
  markaz_link::Packet packet;oued::Sample parsed;
  unsigned accepted=0,rejected=0;
  Pipeline(){id.reset("scenario");}
  bool accept(const char* data,size_t size,uint64_t rx) {
    const char* error=nullptr;oued::Sample value;bool reset=false;
    if(!oued::parseSample(data,size,testSettings(),value,error)||!guard.accept(value,true,reset)){++rejected;return false;}
    engine.ingest(value,rx,reset);parsed=value;++accepted;return true;
  }
  void push(acquisition::Snapshot s,uint64_t now) {
    assert(markaz_link::serialize(s,profile,id,now,packet));
    assert(accept(packet.data,packet.size,now));id.attempted(packet.sourceMs);
  }
};
void record(const char* name,Pipeline& p,uint64_t now) {
  auto w=p.engine.water(now);auto a=p.engine.evaluate(now);
  printf("scenario=%s accepted=%u rejected=%u water=%s status=%s fresh=%u held=%u rate=%.3f eta=%.3f\n",
    name,p.accepted,p.rejected,w.status,oued::name(a.effective),a.fresh,a.held,w.rate,w.eta);
}
int main() {
  // Independent published RFC 4231 HMAC-SHA256 case 1 validates the host backend.
  uint8_t key[20];memset(key,0x0b,sizeof(key));unsigned char digest[32];
  assert(!mbedtls_md_hmac(mbedtls_md_info_from_type(6),key,sizeof(key),reinterpret_cast<const unsigned char*>("Hi There"),8,digest));
  const unsigned char expected[32]={0xb0,0x34,0x4c,0x61,0xd8,0xdb,0x38,0x53,0x5c,0xa8,0xaf,0xce,0xaf,0x0b,0xf1,0x2b,0x88,0x1d,0xc2,0x00,0xc9,0x83,0x3d,0xa7,0x26,0xe9,0x37,0x6c,0x2e,0x32,0xcf,0xf7};
  assert(!memcmp(expected,digest,32));
  Pipeline dry;dry.push(sample(10000,0),10000);assert(dry.parsed.water==0);
  assert(dry.engine.rain(10000).wetness==0);assert(!strcmp(dry.engine.rain(10000).state,"dry_like"));record("dry-zero",dry,10000);
  Pipeline thresholds;
  const double levels[]={10,20,30,40,50};
  const oued::Status states[]={oued::MONITORING,oued::WARNING,oued::HIGH_WARNING,oued::URGENT,oued::OVERFLOW};
  for(unsigned i=0;i<5;++i){thresholds.push(sample(10000+i*30000,levels[i]),10000+i*30000);
    assert(thresholds.engine.evaluate(10000+i*30000).effective==states[i]);}
  record("warning-threshold-transitions",thresholds,130000);
  Pipeline stable;
  for(unsigned i=0;i<7;i++)stable.push(sample(10000+i*30000,10,50),10000+i*30000);
  auto w=stable.engine.water(190000);assert(!strcmp(w.status,"no_sustained_rise"));assert(std::isnan(w.eta));
  assert(stable.engine.rain(190000).wetness==50);assert(fabs(stable.engine.rain(190000).soundIndex-66.6666667)<1e-5);record("stable",stable,190000);
  Pipeline slow;
  for(unsigned i=0;i<7;i++)slow.push(sample(10000+i*30000,10+i),10000+i*30000);
  w=slow.engine.water(190000);assert(!strcmp(w.status,"conditional_projection"));assert(fabs(w.rate-2)<1e-6&&fabs(w.eta-17)<1e-6);record("slow-rise",slow,190000);
  Pipeline rapid;
  for(unsigned i=0;i<7;i++)rapid.push(sample(10000+i*30000,10+i*4),10000+i*30000);
  w=rapid.engine.water(190000);assert(fabs(w.rate-8)<1e-6&&fabs(w.eta-2)<1e-6);assert(rapid.engine.evaluate(190000).effective==oued::URGENT);record("rapid-rise",rapid,190000);
  rapid.push(sample(220000,50),220000);assert(rapid.engine.water(220000).eta==0);assert(rapid.engine.evaluate(220000).effective==oued::OVERFLOW);record("overflow",rapid,220000);
  auto faulty=sample(250000,0);faulty.water.valid=false;faulty.rain.quality=analog_sensor::Quality::AdcError;
  faulty.sound.quality=acoustic::Quality::ReadError;
  rapid.push(faulty,250000);assert(std::isnan(rapid.parsed.water)&&std::isnan(rapid.parsed.raindrop));assert(rapid.parsed.humidity==65);
  auto a=rapid.engine.evaluate(250000);assert(a.effective==oued::OVERFLOW&&a.held&&!a.fresh);record("disconnected-partial-null",rapid,250000);
  auto invalid=sample(280000,0);invalid.waterConfirmed=invalid.rainConfirmed=invalid.soilConfirmed=false;
  rapid.push(invalid,280000);assert(std::isnan(rapid.parsed.water)&&std::isnan(rapid.parsed.humidity));record("invalid-calibration",rapid,280000);
  rapid.push(sample(290000,0),300000);assert(std::isnan(rapid.parsed.water));record("stale-source",rapid,300000);
  assert(!rapid.accept(rapid.packet.data,rapid.packet.size,300001));
  std::string old=slow.packet.data;assert(!slow.accept(old.data(),old.size(),200000));
  record("duplicate",slow,200000);
  slow.push(sample(220000,18),220000);assert(!slow.accept(old.data(),old.size(),220001));record("out-of-order",slow,220001);
  a=rapid.engine.evaluate(500001);assert(!a.fresh&&a.held&&a.effective==oued::OVERFLOW);record("missing-interrupted",rapid,500001);
  rapid.id.reset("rebooted");rapid.push(sample(600000,10),600000);assert(rapid.engine.water(600000).points==1);
  assert(rapid.engine.evaluate(600000).held);record("reboot-recovery-held",rapid,600000);
  for(unsigned i=1;i<=12;i++)rapid.push(sample(600000+i*30000,10),600000+i*30000);
  assert(rapid.engine.evaluate(960000).effective==oued::MONITORING&&!rapid.engine.evaluate(960000).held);record("confirmed-recovery",rapid,960000);
  Pipeline falling;falling.engine.restore(oued::OVERFLOW);
  for(unsigned i=0;i<13;i++)falling.push(sample(10000+i*30000,19-i),10000+i*30000);
  assert(!strcmp(falling.engine.water(370000).status,"falling_level"));assert(falling.engine.evaluate(370000).effective==oued::MONITORING);record("falling-hysteresis",falling,370000);
  const char* malformed="{\"humidity\":65,\"raindrop\":0,\"water_level\":-1,\"rain_sound\":-40}";
  assert(!dry.accept(malformed,strlen(malformed),20000)); // one invalid numeric rejects complete packet
  const char* missing="{\"humidity\":65,\"water_level\":0,\"rain_sound\":-40}";
  assert(!dry.accept(missing,strlen(missing),20000));
  // Actual unchanged sendHaris(), encoder and decoder; only clock/radio/crypto backend are host adapters.
  brain=rapid.engine;virtualNow=960000;harisHelloAt=virtualNow;
  sendHaris();assert(frames==1);haris::Message alert;
  assert(haris::decode(lastFrame.data(),lastFrame.size(),config::HARIS_KEY,alert));
  assert(alert.status==oued::MONITORING&&alert.fresh&&alert.levelMm==100&&alert.ttl==179000);
  assert(!harisInfo.acked&&!harisInfo.displayed&&!harisInfo.played);
  // Changed overflow alert must respect channel guard, last receive gap and IRQ-busy state.
  virtualNow+=30000;brain.ingest(oued::Sample{},virtualNow,true);brain.restore(oued::OVERFLOW);
  radioInterrupt=true;sendHaris();assert(frames==1);radioInterrupt=false;
  lastRadioRx=virtualNow;sendHaris();assert(frames==1);virtualNow+=251;harisHelloAt=virtualNow;
  sendHaris();assert(frames==2);assert(haris::decode(lastFrame.data(),lastFrame.size(),config::HARIS_KEY,alert));
  assert(!alert.fresh&&alert.held&&alert.levelMm==-1&&alert.etaSec==-1&&alert.status==oued::OVERFLOW);
  std::string tampered=lastFrame;tampered[tampered.size()-3]^=1;
  assert(!haris::decode(tampered.data(),tampered.size(),config::HARIS_KEY,alert));
  virtualNow+=30000;nextStatusTx=0;radioFailure=true;auto previousErrors=harisInfo.errors;
  sendHaris();assert(harisInfo.errors==previousErrors+1&&frames==2);radioFailure=false;
  virtualNow+=180001;nextTx=0;nextStatusTx=0;sendHaris();assert(frames==2); // expired hello inhibits status
  harisHelloAt=virtualNow;oued::Sample overflow;overflow.water=50;brain.ingest(overflow,virtualNow,true);
  sendHaris();assert(frames==3);assert(haris::decode(lastFrame.data(),lastFrame.size(),config::HARIS_KEY,alert));
  assert(alert.status==oued::OVERFLOW&&alert.fresh&&alert.levelMm==500&&alert.etaSec==0);
  StaticJsonDocument<6144> report;oued::LinkInfo li;
  oued::snapshot(report,rapid.engine,960000,settings,li,harisInfo,"synthetic",1,false,"percent","percent","depth_cm","dbfs");
  assert(report["rain"]["rainfall_mm_h"].isNull());assert(!report["field_deployment_approved"].as<bool>());
  puts("PASS pipeline scenarios, actual engine/normalization/hysteresis, sendHaris scheduling and signed alert encode/decode; no hardware used");
}
