#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>
#include "markaz_profile.h"

namespace link_runtime {
using namespace markaz_link;
static Profile profile = markaz_configuration::profile();
static Selection desired;
static Mode mode = Mode::Unconfigured, proposedMode = Mode::Unconfigured;
static Band proposedBand = Band::Unconfirmed;
static uint64_t proposedAt = 0;
static bool changed = false, radioReady = false, transmitting = false;
static uint64_t nextRadioInit = 0, txDeadline = 0;
static uint32_t estimatedAirMs = 0;
static Identity identity;
static AirtimeGate gate;
static Packet pendingPacket;

static const char* name() {
  return mode == Mode::Secure ? "SECURE" : mode == Mode::Markaz ? "MARKAZ" : "TX LOCKED";
}
static void newIdentity() {
  char boot[17];
  snprintf(boot, sizeof(boot), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  identity.reset(boot);
}
static void load() {
  Preferences prefs;
  if (prefs.begin("raqib_link", true)) {
    Selection stored;
    if (prefs.getBytesLength("mode_v1") == sizeof(stored) &&
        prefs.getBytes("mode_v1", &stored, sizeof(stored)) == sizeof(stored) && validSelection(stored, profile)) {
      desired = stored; changed = true;
    }
    prefs.end();
  }
  newIdentity();
}
static void status() {
  Serial.printf("[LINK] mode=%s radio=%u profile=%08lx compatible=%u seq=%lu boot=%s next_ms=%llu attempts=%lu errors=%lu air_ms=%lu\n",
    name(), unsigned(radioReady), (unsigned long)profile.fingerprint, unsigned(compatible(profile)),
    (unsigned long)identity.nextSequence, identity.boot, (unsigned long long)gate.nextMs,
    (unsigned long)gate.attempted, (unsigned long)gate.errors, (unsigned long)estimatedAirMs);
  Serial.printf("[LINK] MARKAZ frequency=%luHz bw=%luHz sf=%u cr=4/%u sync=0x%02x preamble=%u crc=%u iq=%u explicit=%u power=%d dBm max=255 interval=%lu jitter=%lu cap=%.2f%%\n",
    (unsigned long)profile.frequencyHz, (unsigned long)profile.bandwidthHz, unsigned(profile.sf), unsigned(profile.cr),
    unsigned(profile.sync), unsigned(profile.preamble), unsigned(profile.crc), unsigned(profile.invertIq),
    unsigned(profile.explicitHeader), int(profile.txDbm), (unsigned long)profile.intervalMs,
    (unsigned long)profile.jitterMs, profile.airtimePercent);
  if (!compatible(profile)) Serial.println("[LINK] MARKAZ unavailable: supply a confirmed active receiver profile in RAQIB");
}
static bool command(const char* line) {
  if (!strcmp(line, "link status")) status();
  else if (!strcmp(line, "link select secure") || !strcmp(line, "link select markaz")) {
    proposedMode = !strcmp(line, "link select secure") ? Mode::Secure : Mode::Markaz;
    proposedBand = Band::Unconfirmed;
    proposedAt = acoustic_runtime::clockMs();
    Serial.println("[LINK] mode staged; set link band 433 or 868 after verifying board/antenna, then link confirm within 60s");
  } else if (!strcmp(line, "link band 433") || !strcmp(line, "link band 868")) {
    proposedBand = !strcmp(line, "link band 433") ? Band::Low433 : Band::High868;
    Serial.println("[LINK] RF hardware band staged. Confirmation also affirms the permitted operating channel and power.");
  } else if (!strcmp(line, "link confirm")) {
    if (acoustic_runtime::clockMs() - proposedAt > 60000 || !allowed(proposedMode, proposedBand, profile)) {
      proposedMode = Mode::Unconfigured;
      Serial.println("[LINK] confirmation refused: missing, expired or incompatible mode/profile/hardware band");
      return true;
    }
    Selection next;
    next.mode = proposedMode; next.band = proposedBand;
    next.fingerprint = proposedMode == Mode::Markaz ? profile.fingerprint : 0;
    next.check = selectionCheck(next);
    Selection verify;
    Preferences prefs;
    const bool opened = prefs.begin("raqib_link", false);
    const bool saved = opened && prefs.putBytes("mode_v1", &next, sizeof(next)) == sizeof(next) &&
      prefs.getBytesLength("mode_v1") == sizeof(verify) &&
      prefs.getBytes("mode_v1", &verify, sizeof(verify)) == sizeof(verify) &&
      !memcmp(&next, &verify, sizeof(next)) && validSelection(verify, profile);
    if (opened) prefs.end();
    proposedMode = Mode::Unconfigured;
    if (saved) { desired = next; changed = true; Serial.println("[LINK] saved; switching at the next main-loop boundary"); }
    else Serial.println("[LINK] mode persistence failed; active mode retained");
  } else if (!strcmp(line, "link off")) {
    proposedMode = Mode::Unconfigured;
    proposedBand = Band::Unconfirmed;
    Preferences prefs;
    bool saved = false;
    if (prefs.begin("raqib_link", false)) {
      saved = !prefs.isKey("mode_v1") || prefs.remove("mode_v1"); prefs.end();
    }
    desired = Selection{}; changed = true;
    Serial.println(saved ? "[LINK] TX disabled and stored selection cleared" : "[LINK] TX disabled now; clearing stored selection FAILED");
  } else if (!strcmp(line, "link") || !strncmp(line, "link ", 5)) {
    Serial.println("[LINK] use link select secure|markaz, link band 433|868, link confirm, link status, link preview, link off");
  } else return false;
  return true;
}
} // namespace link_runtime
