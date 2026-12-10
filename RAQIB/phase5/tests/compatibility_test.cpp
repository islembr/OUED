#include <algorithm>
#include <cmath>
using std::isfinite;
// GCC 5 host shim only; authoritative engine.h uses C++17 std::clamp.
#if __cplusplus < 201703L
namespace std { template<class T> const T& clamp(const T& v,const T& lo,const T& hi) { return v<lo?lo:hi<v?hi:v; } }
#endif
#include "markaz_telemetry.h"
#include "input.h"
#include <assert.h>
#include <string>
using namespace markaz_link;
Profile profile() {
  Profile p; p.receiverEnabled=true; p.frequencyHz=868000000;
  p.soil=p.rain=Unit::Percent; p.water=Unit::DepthCm; p.sound=Unit::Dbfs;
  p.staleMs=180000; p.intervalMs=40000; p.fingerprint=1; return p;
}
acquisition::Snapshot snapshot(uint64_t now) {
  acquisition::Snapshot s; s.waterConfirmed=s.rainConfirmed=s.soilConfirmed=true;
  s.mountingHeight=100; s.water.valid=true; s.water.depthCm=0; s.water.filteredCm=100;
  s.rain.quality=s.soil.quality=analog_sensor::Quality::Valid;
  s.rain.percent=20; s.soil.percent=30; s.rain.filtered=2000; s.soil.filtered=2500;
  s.rain.historyAgeMs=400; s.soil.historyAgeMs=1000; s.water.historyAgeMs=200;
  s.sound.quality=acoustic::Quality::Valid; s.sound.dbfs=-40; s.sound.rms=.01;
  s.waterTime=s.rainTime=s.soilTime=s.soundTime={true,now,0}; return s;
}
oued::Settings settings() {
  oued::Settings c; c.soil=c.rain=oued::Unit::Percent; c.water=oued::Unit::DepthCm;
  c.sound=oued::Unit::Dbfs; c.staleMs=180000;
  c.warning=20;c.high=40;c.urgent=60;c.overflow=80;return c;
}
bool parse(const Packet& p, oued::Sample& out, const oued::Settings& c=settings()) {
  const char* error; out=oued::Sample{}; return oued::parseSample(p.data,p.size,c,out,error);
}
int main() {
  auto p=profile(); auto s=snapshot(10000); Identity id; id.reset("testboot1"); Packet pkt;
  oued::Sample parsed; assert(serialize(s,p,id,10010,pkt)); assert(pkt.size<=255);
  assert(parse(pkt,parsed)); assert(parsed.water==0 && parsed.humidity==30 && parsed.raindrop==20);
  assert(parsed.sound==-40 && parsed.sourceMs==9000 && parsed.ageMs==1010);
  printf("example=%s\n",pkt.data);
  assert(serialize(s,p,id,10010,pkt,300));assert(parse(pkt,parsed));assert(parsed.ageMs==1310);
  assert(serialize(s,p,id,10010,pkt,1600));assert(parse(pkt,parsed));assert(std::isnan(parsed.water));
  assert(serialize(s,p,id,10010,pkt));assert(parse(pkt,parsed));
  oued::Engine engine(settings()); oued::SourceGuard guard; bool reset=false;
  assert(guard.accept(parsed,true,reset)); engine.ingest(parsed,10010,reset);
  assert(engine.water(10010).level==0); assert(!guard.accept(parsed,true,reset));
  id.attempted(pkt.sourceMs); assert(!serialize(s,p,id,10010,pkt));
  for(unsigned n=1;n<=3;++n) {
    s=snapshot(10000+n*40000);s.water.depthCm=n*10;
    assert(serialize(s,p,id,10010+n*40000,pkt));assert(parse(pkt,parsed));
    assert(guard.accept(parsed,true,reset));engine.ingest(parsed,10010+n*40000,reset);
    assert(engine.water(10010+n*40000).level==n*10);id.attempted(pkt.sourceMs);
  }
  id.reset("faultboot");s=snapshot(200000);s.water.valid=false;
  s.rain.quality=analog_sensor::Quality::AdcError;s.soilConfirmed=false;
  s.sound.quality=acoustic::Quality::Stale;
  assert(serialize(s,p,id,200010,pkt));assert(parse(pkt,parsed));
  assert(std::isnan(parsed.water)&&std::isnan(parsed.humidity)&&std::isnan(parsed.raindrop)&&std::isnan(parsed.sound));
  engine.restore(oued::WARNING);engine.ingest(parsed,200010,true);
  assert(std::isnan(engine.water(200010).level));assert(!engine.fresh(400011));
  s=snapshot(10000);id.reset("stale");assert(serialize(s,p,id,20000,pkt));assert(parse(pkt,parsed));
  assert(std::isnan(parsed.water)&&std::isnan(parsed.humidity)); // old sensor values -> null
  s=snapshot(10000);s.water.depthCm=401;s.sound.dbfs=1;s.rain.filtered=5000;
  assert(serialize(s,p,id,10010,pkt));assert(parse(pkt,parsed));
  assert(std::isnan(parsed.water)&&std::isnan(parsed.sound)&&std::isnan(parsed.raindrop));
  auto wrong=settings();wrong.sound=oued::Unit::Index;
  s=snapshot(10000);assert(serialize(s,p,id,10010,pkt));assert(!parse(pkt,parsed,wrong));
  auto distance=p;distance.water=Unit::DistanceCm;distance.datum=100;
  assert(serialize(s,distance,id,10010,pkt));auto dc=settings();dc.water=oued::Unit::DistanceCm;dc.datum=100;
  assert(parse(pkt,parsed,dc));oued::Engine de(dc);de.ingest(parsed,10010);assert(de.water(10010).level==0);
  s.water.filteredCm=110;assert(serialize(s,distance,id,10010,pkt));assert(parse(pkt,parsed,dc));assert(std::isnan(parsed.water));
  s=snapshot(10000);auto index=p;index.sound=Unit::Index;index.quiet=-80;index.strong=-20;
  assert(serialize(s,index,id,10010,pkt));assert(parse(pkt,parsed,wrong));assert(parsed.sound>66&&parsed.sound<67);
  auto adc=p;adc.soil=adc.rain=Unit::Adc;s.soilConfirmed=s.rainConfirmed=false;
  assert(serialize(s,adc,id,10010,pkt));auto ac=settings();ac.soil=ac.rain=oued::Unit::Adc;
  assert(parse(pkt,parsed,ac));assert(parsed.humidity==2500);
  const char* error; oued::Sample bad;
  for(const auto& text:{std::string("{}"),std::string("{\"humidity\":0,\"humidity\":0}"),std::string(256,'x'),std::string("[]")})
    assert(!oued::parseSample(text.data(),text.size(),settings(),bad,error));
  char small[8];Writer w(small,sizeof(small));w.text("12345678");assert(w.size()==0);
  Identity rollover;rollover.reset("old");rollover.nextSequence=UINT32_MAX;
  s=snapshot(10000);assert(serialize(s,p,rollover,10010,pkt));assert(parse(pkt,parsed));
  oued::SourceGuard rg;assert(rg.accept(parsed,true,reset));rollover.attempted(pkt.sourceMs);
  assert(rollover.exhausted&&!serialize(s,p,rollover,10010,pkt));
  rollover.reset("reboot");assert(serialize(s,p,rollover,10010,pkt));assert(parse(pkt,parsed));
  assert(rg.accept(parsed,true,reset)&&reset);assert(!rg.accept(parsed,true,reset));
  rollover.reset("old");s=snapshot(20000);assert(serialize(s,p,rollover,20010,pkt));assert(parse(pkt,parsed));assert(!rg.accept(parsed,true,reset));
  assert(!compatible(Profile{}));auto mismatch=p;mismatch.frequencyHz=433000000;assert(!compatible(mismatch));
  assert(allowed(Mode::Secure,Band::Low433,p));assert(!allowed(Mode::Secure,Band::High868,p));
  assert(allowed(Mode::Markaz,Band::High868,p));assert(!allowed(Mode::Markaz,Band::Low433,p));
  Selection selection;selection.mode=Mode::Markaz;selection.band=Band::High868;selection.fingerprint=p.fingerprint;
  selection.check=selectionCheck(selection);assert(validSelection(selection,p));
  auto persisted=selection;assert(validSelection(persisted,p));++p.fingerprint;assert(!validSelection(persisted,p));p=profile();
  persisted.check^=1;assert(!validSelection(persisted,p));assert(!validSelection(Selection{},p));
  AirtimeGate gate;assert(gate.due(0));assert(gate.budget(p,300));assert(!gate.budget(p,500));
  gate.reserve(1000,p,300,123);assert(!gate.due(2000)&&gate.attempted==1);
  ++gate.errors;assert(!gate.due(2000)); // failed radio consumes its quiet interval, no retry flood
  const uint64_t next=gate.nextMs;assert(gate.due(next));assert(next>=41000&&next<=41250);
  s=snapshot(uint64_t(UINT32_MAX)+10000);id.reset("wrap");assert(serialize(s,p,id,uint64_t(UINT32_MAX)+10010,pkt));
  assert(parse(pkt,parsed)&&parsed.sourceMs>UINT32_MAX);
  water::Acquisition water;water.cfg.staleMs=1000;water.setHeight(100);
  water.sample(5820,100);water.sample(5820,900);water.sample(5820,1800);assert(water.reading.historyAgeMs==1700);
  analog_sensor::Channel<> channel(1500);analog_sensor::Calibration cal; // actual filter timestamps with irregular scheduling
  cal.dry=3000;cal.wet=1000;cal.polarity=analog_sensor::Polarity::Falling;
  channel.configure(cal);for(unsigned t=100;t<=4100;t+=1000)channel.sample(2000,t);
  assert(channel.reading(4100).historyAgeMs==4000);
  puts("PASS actual MARKAZ parser, engine, replay guard; serializer, timing, mode records, airtime and fault cases");
}
