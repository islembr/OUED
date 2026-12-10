#define __USE_MINGW_ANSI_STDIO 1
#include <math.h>
#include <stdint.h>
#include <assert.h>
static uint64_t testClock=1000;
namespace acoustic_runtime { static uint64_t clockMs() {return testClock;} }
#include "link_runtime.h"
using namespace link_runtime;
void reboot() {
  desired=Selection{};changed=false;mode=Mode::Unconfigured;proposedMode=Mode::Unconfigured;
  proposedBand=Band::Unconfirmed;load();
}
int main() {
  (void)transmitting;(void)nextRadioInit;(void)txDeadline;(void)pendingPacket;
  reboot();assert(!changed&&!validSelection(desired,profile));
  assert(!command("status"));assert(command("link status"));
  command("link select secure");command("link confirm");assert(!changed); // band missing
  command("link select secure");command("link band 868");command("link confirm");assert(!changed);
  command("link select secure");command("link band 433");command("link confirm");
  assert(changed&&desired.mode==Mode::Secure);reboot();assert(changed&&desired.mode==Mode::Secure);
  changed=false;auto old=desired;
  command("link select markaz");command("link band 868");command("link confirm");
  assert(!changed&&desired.mode==Mode::Secure); // no downgrade with unconfirmed profile
  command("link select secure");command("link band 433");testClock+=60001;command("link confirm");assert(!changed);
  test_store::writeFails=true;command("link select secure");command("link band 433");command("link confirm");
  assert(!changed&&!memcmp(&old,&desired,sizeof(old)));test_store::writeFails=false;
  command("link off");assert(changed&&desired.mode==Mode::Unconfigured);reboot();assert(!changed);
  profile.receiverEnabled=true;profile.frequencyHz=868000000;profile.soil=profile.rain=Unit::Percent;
  profile.water=Unit::DepthCm;profile.sound=Unit::Dbfs;profile.staleMs=180000;profile.intervalMs=40000;profile.fingerprint=1;
  command("link select markaz");command("link band 868");command("link confirm");assert(changed&&desired.mode==Mode::Markaz);
  reboot();assert(changed&&desired.mode==Mode::Markaz);
  ++profile.fingerprint;reboot();assert(!changed&&desired.mode==Mode::Unconfigured);
  --profile.fingerprint;test_store::blob[0]^=1;reboot();assert(!changed);
  test_store::openFails=true;reboot();assert(!changed);test_store::openFails=false;
  command("link off");reboot();assert(!changed);
  puts("PASS actual link commands, explicit bands, timeout, mode restore, off, storage failures and profile/corrupt-record locks");
}
