"""Assemble Phase 5 reports from successful offline validation artifacts."""
from pathlib import Path
import hashlib
import json
import re
import sys
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent

def write(name,text):
    (HERE/name).write_text(text.strip()+"\n",encoding="utf-8")

def main():
    builds=[]
    for name,label in (("sender","Production sender, locked profile"),("active-profile","Sender, synthetic active MARKAZ profile"),("receiver","Unchanged Node A receiver")):
        log=(HERE/(name+"-build.log")).read_text(encoding="utf-8-sig")
        flash=re.search(r"Sketch uses (\d+) bytes",log);ram=re.search(r"Global variables use (\d+) bytes",log)
        assert flash and ram and "error:" not in log,(name,"Build incomplete or failed")
        builds.append(dict(build=label,flash=int(flash[1]),ram=int(ram[1]),log=name+"-build.log"))
    tests=json.loads((HERE/"test-results.json").read_text())
    assert len(tests)==17 and all(row["returncode"]==0 for row in tests),"Tests incomplete"
    integrity=json.loads((HERE/"integrity.json").read_text())
    assert integrity["after_tests"]["pass_integrity"]
    rows="\n".join(f"| {b['build']} | {b['flash']:,} | {b['ram']:,} | PASS |" for b in builds)
    entries=json.loads((HERE/"entry_hashes.json").read_text())
    changed=[path for path,digest in entries.items() if hashlib.sha256((ROOT/path).read_bytes()).hexdigest()!=digest]
    changes="\n".join("- `"+p+"`" for p in changed)
    write("RESULTS.md",f"""
# Phase 5 — offline implementation and validation

Date: 2026-12-10. Scope: RAQIB only. MARKAZ/HARRIS were read-only. No board was flashed, no live RF packet was sent, and no physical validation is claimed. Phase 6 was not started.

## Outcome and deployment blocker

Two explicitly confirmed, persisted modes are implemented: original secure standalone and direct MARKAZ JSON. The production image starts with TX locked unless it restores a valid confirmed selection. Acquisition, calibration, coherent snapshots and diagnostics continue while locked. There is no automatic downgrade.

The supplied authoritative reference is **not a live deployment profile**: `config/example.json` has `radio_confirmed=false`, `frequency_mhz=null`, and all sensor units `unknown`. The fallback firmware header has `RADIO_ENABLED=false`; its 868 MHz example does not establish an active radio channel. No active `config/local.json` or `firmware/include/local_config.h` was found. RAQIB cannot make that disabled MARKAZ receive without changing the protected receiver. This remains a blocker under the permanent constraint. An operator may supply evidence of an already configured, enabled external MARKAZ deployment; RAQIB can then import its supported profile without writing any reference file. No arbitrary live frequency or units were selected here.

## Changes

Existing files changed:

{changes}

New production headers: `markaz_telemetry.h` (portable profile validation, bounded JSON, identity, mode records, airtime gate), `markaz_profile.h` (deliberately locked deployment placeholder), and `link_runtime.h` (serial confirmation, Preferences persistence and diagnostics), all beside the sender sketch.

The sender routes coherent snapshots to the selected mode, cancels pending secure handshake work on a confirmed switch, configures the MARKAZ SX1262 separately and uses asynchronous `startTransmit`/`finishTransmit`. The original secure crypto region, binary offsets, RF defines and `initRadio` are unchanged by regression hashes. There is no new ACK or retry protocol. Water/ADC readings gain internal filter-history ages based on actual retained sample timestamps, including irregular schedules and uint32 wrap; acquisition/filter behavior and wire layout remain unchanged. The unchanged receiver and dashboards still serve secure mode; direct MARKAZ diagnostics use serial/OLED and JSON preview.

All eight requested Markdown reports, profile generator, compile-fixture staging script, validation runner, report generator, tests/stubs, build/test logs, integrity evidence and manifests are inside `phase5`. The complete file/hash inventory is in `file-manifest.json`; firmware image SHA-256 values and ESP32-S3 chip IDs are included. Retained `.build` directories include firmware and native artifacts. The active-profile fixture is marked **COMPILE ONLY — DO NOT FLASH**, and does not overwrite the production profile.

## Builds and regression

Target: `esp32:esp32:heltec_wifi_lora_32_V3`, ESP32-S3. Arduino ESP32 3.3.12; RadioLib 8.0.0; SSD1306 2.5.18; GFX 2.0.0; BusIO 1.17.4. Retained Phase 3 toolchain was used without changing reference dependencies. All three builds compiled and linked successfully.

| Build | Program bytes | Static RAM bytes | Result |
|---|---:|---:|---|
{rows}

Phase 4 sender baseline: 470,160 / 28,928 bytes. Production sender delta: {builds[0]['flash']-470160:+,} program bytes and {builds[0]['ram']-28928:+,} static RAM bytes. Receiver remains 411,016 / 26,384 bytes. Runtime heap, task stack high-water marks, real SPI/flash latency and radio timing require hardware measurements; static RAM is not total runtime usage.

The existing unused sender `getI32LE` warning remains in the preserved crypto region; it was not removed or suppressed. The receiver build has no sketch warnings. Initial native/ESP32 execution hit Windows sandbox DLL relocation failures; approved unrestricted compiler runs succeeded. An initial string-literal compilation error and Windows host printf-mode issue were corrected before final validation. Logs reflect final results.

All Phase 1–4 native, Python and embedded dashboard JavaScript checks passed. New tests exercise the actual unchanged MARKAZ parser/engine/replay guard, serializer, timing, persisted mode records and actual serial mode commands with simulated Preferences. Seventeen subprocess invocations succeeded (native compile/run pairs, Python suites, JavaScript suites); Python totals: 8 Phase 1, 3 Phase 2, 2 Phase 3, 4 profile tests, with multiple subcases. See [test evidence](COMPATIBILITY_TESTS.md), `validation.log` and `test-results.json`.

## Integrity and readiness

All **3,134** protected paths and SHA-256 values matched the original Phase 1 baseline and original ZIP, before Phase 5 implementation, before final tests and after final tests. Added, deleted and modified counts: **0 / 0 / 0**. `integrity.json` retains machine-readable comparisons, and `entry_hashes.json` records the RAQIB entry baseline. Original inventory hash recorded by prior audits: `a08331e47d61a57393c8eabe261b42c67152c909041e2ddb162bf8eab7d84eeb`. This is not a replacement for per-file comparison.

Software implementation and offline validation are complete. Live integration is blocked by the absent active profile and pending hardware/RF commissioning. Plain JSON has no application authentication or encryption. Half-duplex collisions and warning delivery remain unverified. Phase 6 must not be treated as deployment-ready solely from these results. See [hardware checklist](HARDWARE_TEST_CHECKLIST.md) and [configuration guide](CONFIGURATION_GUIDE.md).
""")
    write("MARKAZ_PROTOCOL.md","""
# Authoritative MARKAZ interface

Sources reopened for Phase 5: `phase1/MARKAZ_COMPATIBILITY.md`, Phase 4 RESULTS/ARCHITECTURE/TIMING_ANALYSIS, and protected `sentine-master/sentine-master/{config/example.json,firmware/include/config.example.h,firmware/include/input.h,firmware/include/json_guard.h,firmware/include/engine.h,firmware/src/main.cpp}` and existing profile/validation documentation. These references were not modified, built or regenerated. The native compatibility test includes `input.h` and its actual ArduinoJson dependency directly from the protected tree, with build outputs only inside RAQIB.

## Compatibility matrix

| Requirement | Authoritative MARKAZ | RAQIB Phase 5 response |
|---|---|---|
| Enabled receiver | Supplied example unconfirmed/disabled; no active profile | Locked production profile; live interoperability blocker |
| RF | Exact configured channel and SX1262 settings, explicit header, max 255 bytes | Separate imported MARKAZ profile; existing secure 433.92 MHz profile preserved |
| Message | Flat JSON; four required sensors; supported optional metadata | Eight bounded keys; no binary/handshake in MARKAZ mode |
| Soil / rain | Configured ADC or percent units, generic unknown accepted but semantically incomplete | Explicit known-unit requirement; filtered ADC or confirmed relative percent |
| Water | Depth cm, or distance cm with receiver datum and accepted envelope | Depth directly; distance only when receiver datum matches confirmed RAQIB mounting height |
| Sound | dBFS or index with configured reference endpoints | dBFS directly; index only with explicit RAQIB dBFS mapping |
| Invalid fields | Required names may have JSON null | Null per invalid source; never invalid zero or -1 depth |
| Age | `age_ms` unsigned integer <= receiver stale limit | Oldest contributing filter sample, transport allowance; stale sensor fields null |
| Identity | Optional metadata, but once sequenced no legacy downgrade | Always boot/seq/ms/age; increasing source time and per-attempt sequence |
| Receiver replay guard | Strictly increasing seq and source ms within boot; last 8 retired boot IDs rejected | New random boot epoch on reboot, seq exhaustion, mode switch or water datum change |
| Expected interval | Configured 1–60 s if supplied; stale 5–180 s, >=3 expected intervals | Import exact expected interval; conservative extra age/jitter budget; airtime may block unsustainable profiles |
| Authentication | No RAQIB application MAC/encryption in JSON parser | Explicit unauthenticated mode; separate secure standalone retained |
| HARRIS route | MARKAZ owns authenticated warning/ACK exchange | No RAQIB imitation of HARRIS traffic, no ACK invented, sparse telemetry/no retry burst |

MARKAZ role fields, when present, must be `type=telemetry`, `src=raqib`, `dst=markaz`; they are optional and omitted to reduce airtime. Unknown additional diagnostics are not required or relied upon. Null water clears trend and produces unavailable water; it can hold an existing warning according to MARKAZ policy. Fresh packet reception is not equivalent to valid water. Complete silence eventually gives `raqib_stale`, and is not evidence of safety. Null sensor values cannot communicate a specific failure reason; detailed quality stays local.

## Shared MARKAZ/HARRIS channel

HARRIS authentication is a separate MARKAZ↔HARRIS HMAC challenge/ACK protocol. RAQIB neither receives those credentials nor participates. MARKAZ transmits only after a valid hello, with hello/ACK windows of 180 s and at least 250 ms since last radio reception. Its own TX occupancy is capped at configured airtime percentage (example 1%), with `ceil(air_ms*100/cap)+20 ms` spacing. Heartbeat is configured 30–180 s (example 60 s) with 0–499 ms jitter. When HARRIS is enabled, max-255-byte status airtime guard spacing must fit <=120 s; warning TTL is limited by remaining RAQIB freshness.

RAQIB has no shared clock, reserved slot or carrier guarantee. Its interval plus small jitter and occupancy gate reduce channel use; they do not reserve airtime for an urgent warning. LoRa is half duplex: MARKAZ can miss RAQIB while warning HARRIS, and simultaneous packets can collide. No successful RF TX status establishes reception or warning playback. Reboot-driven traffic, competing nodes, deployment intervals, legal aggregate occupancy and HARRIS latency need bench and field validation.

If the unchanged deployment has incompatible units/datum, no enabled receiver, a physically incompatible board/channel, or RF settings whose airtime cannot meet its fixed cadence/freshness, stop and report a blocker. Do not modify reference profiles to make tests pass. Sensor reference endpoints and hazard thresholds also require an operator-confirmed physical installation; parser acceptance alone does not validate policy calibration.
""")
    write("RADIO_CONFIGURATION.md","""
# Radio profiles and channel occupancy

There is no confirmed active MARKAZ frequency in this workspace. The following distinguishes authoritative example/fallback values from a deployment. `configure_profile.py` refuses the supplied disabled example.

| Parameter | MARKAZ example/fallback | Secure standalone (unchanged) |
|---|---|---|
| Frequency | JSON null; fallback 868 MHz but RADIO_ENABLED=false | 433.920 MHz |
| Bandwidth | 125 kHz | 500 kHz |
| Spreading factor | 7 | 6 |
| Coding rate | 4/5 | 4/5 |
| Sync | 0x12 | 0x12 |
| TX power | +5 dBm | +5 dBm |
| Preamble | 8 symbols | 8 symbols |
| CRC / IQ / header | Enabled / normal / explicit | Original RadioLib setup unchanged |
| TCXO / switch | 1.8 V / DIO2 RF switch | Original Heltec setup unchanged |
| Payload | <=255 bytes, no terminating NUL | Original encrypted 81-byte ping /33-byte pong and handshakes |

For direct mode, RAQIB imports frequency 863–928 MHz, BW125/250/500 kHz, SF5–12, CR4/5–4/8, sync0–255, preamble6–65535, CRC and IQ flags, explicit header, power−9..+14 dBm from a confirmed supported live profile. These are software-validator bounds, **not permission to use every channel**. Band confirmation `868` denotes the high-band deployment family, including a verified 915 MHz variant where appropriate; it does not prove that every antenna/front-end covers the entire software range. Secure mode requires the 433 MHz hardware path. Mode switching cannot retune an incompatible RF matching network or antenna.

Radio GPIOs remain Heltec NSS8/SCK9/MOSI10/MISO11/RST12/BUSY13/DIO1=14; board Vext/OLED and all sensor pins are unchanged. Verify the actual board marking, module front end, antenna tuning and regional variant independently before confirming either band. Never transmit without the correct antenna/load.

Before physical RF testing, the operator must identify the deployment country, permitted channel/sub-band, equipment authorization, EIRP including antenna gain, permitted power, duty/occupancy or channel-access requirements and site restrictions. No country-specific legal compliance is asserted by this software. The 1% engineering cap is not a universal regulatory authorization.

## Timing

Direct TX uses RadioLib 8 `getTimeOnAir(payload_size)` in microseconds, rounded up to milliseconds. It reserves at least `max(interval_ms, ceil(air_ms*100/cap_percent)+20)` plus 0..jitter_ms. Cap is configurable 0.1–1%. A packet is blocked if its required occupancy interval exceeds the configured cadence. Failed start/completion attempts consume sequence and quiet time; there are no immediate retries or diagnostic radio packets. Quiet time is retained across in-process mode changes; it is not an NVS duty-cycle ledger across power cycles. Avoid repeated restarts during RF operation.

Standard LoRa illustrative SF7/BW125/CR4/5/preamble8/explicit/CRC airtime is about 189.7 ms at 112 payload bytes, and 399.6 ms at 255 bytes. At a 40 s cadence this is about 0.47% and 1.00% before the 20 ms guard. The 255-byte worst case therefore fails that exact cadence cap slightly, while typical shorter frames can pass. RadioLib's runtime estimate for the actual configured packet decides; an imported slow SF profile may be refused by the airtime gate even when other RF parameters match.

The direct path initiates TX asynchronously, polls DIO1/raw SX1262 TX_DONE, then finishes or aborts at estimated airtime+500 ms. Sensor services continue between polls. SPI setup, radio init/recovery and Preferences writes remain synchronous; the secure path intentionally retains its existing blocking handshake/TX operations. The JSON age includes worst-case 255-byte airtime plus a 20 ms software allowance, and sensor validity is reevaluated for that expected arrival. That allowance is an engineering estimate requiring physical timing validation; no hard real-time bound is claimed.
""")
    write("TELEMETRY_SCHEMA.md","""
# MARKAZ JSON schema and sensor meanings

One flat UTF-8/ASCII JSON object, <=255 transmitted bytes, no NUL terminator. Writer capacity is 256 including its local terminator. Overflow rejects the entire packet. Numbers use at most three fractional digits; this formatting precision is not sensor accuracy. The unchanged JSON guard accepts up to 16 unique unescaped ASCII keys (1–32 characters); nested structures, duplicate keys and concatenated objects are rejected.

| Field | Type/range sent | Meaning |
|---|---|---|
| `humidity` | null or 0..4095 ADC /0..100 percent | Soil filtered ADC or confirmed relative moisture; not scientific VWC |
| `raindrop` | null or 0..4095 ADC /0..100 percent | Rain plate filtered ADC or confirmed relative wetness; not mm/h |
| `water_level` | null or 0..400 cm | Configured depth, or compatible measured distance |
| `rain_sound` | null or −120..0 dBFS /0..100 index | Digital acoustic level; not dB SPL or rain intensity |
| `boot` | 1..16 alphanumeric, `_` or `-` | Random 16-character acquisition/transmission epoch |
| `seq` | integer 1..4294967295 | Monotonic attempt counter within epoch |
| `ms` | integer 0..9007199254740991 | Oldest contributing source time in 64-bit uptime milliseconds |
| `age_ms` | unsigned integer <= receiver stale limit | Source/filter age plus conservative transport allowance |

The first four names are mandatory even when values are null. MARKAZ accepts optional `water_ok`; RAQIB uses null directly. Numeric negative sentinels are forbidden for depth, even with `water_ok=false`, because numeric range validation precedes that flag. The existing secure packet retains its own −1 water sentinel plus valid/status bytes and UINT16_MAX analog sentinels/flags; those bytes are never interpreted as direct JSON.

Example produced and accepted by the actual parser:

```json
{"humidity":30,"raindrop":20,"water_level":0,"rain_sound":-40,"boot":"testboot1","seq":1,"ms":9000,"age_ms":1010}
```

This is a test example with zero transport allowance. Runtime increases age for the configured RF path. Valid zero depth remains numeric zero. For missing calibration, no echo, unreliable/out-of-range water, stale data or disabled water, send `water_level:null`. Invalid/rail/unstable ADC and unavailable acoustic fields are independently null. An all-null packet reports a current fault observation; it does not make an old valid measurement fresh or clear an existing warning. Internal fault codes, raw readings and calibration provenance remain available locally; MARKAZ's schema cannot distinguish individual null causes.

## Conversions and calibration

ADC output is filtered counts, not voltage or raw instantaneous ADC. Percent output requires operator-confirmed Phase 2 endpoints; provisional normalization is not published as a calibrated percent. ADC mode can expose a valid filtered count with provisional calibration, but cannot prove physical wetness. Operator verification of MARKAZ rain dry/wet references against the actual sensor and selected units is required; a conflicting endpoint direction or unknown reference makes environmental interpretation uncommissioned even if parsing succeeds. Soil percent is relative to its own independent calibration.

Depth is `max(0, confirmed_mounting_height - filtered_distance)` and is transmitted directly in depth mode. In distance mode, send filtered measured distance only when receiver datum equals RAQIB height within 0.01 cm, within configured receiver limits and <= datum; MARKAZ performs its one depth conversion. A distance above datum is null rather than a fabricated datum value or negative depth. No automatic migration of unconfirmed water calibration occurs.

dBFS uses Phase 3's validated digital amplitude convention without subtracting the stored noise floor. Digital-zero/nonpositive RMS and invalid acoustic quality become null. Index requires explicit RAQIB-only quiet/strong dBFS endpoints: `clamp(100*(dbfs-quiet)/(strong-quiet),0,100)`. This is an engineering index, not a rain classification. Receiver sound quiet/strong references must be meaningful in its selected units; the adapter cannot scientifically calibrate them.

## Freshness and epochs

The serializer copies the coherent snapshot, reevaluates sensor freshness at expected arrival, and preserves each sensor's invalid state. Latest-source stale limits remain 1000 ms water, 1500 ms rain/soil and 1000 ms sound. The shared `ms` is the minimum of actual retained water/ADC filter-window start times and the conservative acoustic start (completed minus 500 ms window and up to 60 ms DMA). Startup underflow saturates to zero. This deliberately ages every contributing field by the oldest source because MARKAZ has no per-field time. Filter age can be greater than latest-source age; `age_ms` reflects that, rather than claiming a median is instantaneous.

If every field is null, the actual local observation time is used. A valid contributing source that is too old, a non-increasing source timestamp within the epoch, an invalid profile/identity or overflow suppresses the packet; the next attempt waits the normal interval. Sequence is consumed once an RF start is attempted, including failures. Preview consumes nothing. At UINT32_MAX a new random boot ID is created before the next send; no sequence wrap within a boot is sent. Reboot, explicit mode transitions and water datum/confirmation changes renew the epoch. The independent Phase 4 diagnostic snapshot counter is not the telemetry attempt counter. `esp_timer_get_time()/1000` supplies 64-bit uptime; per-filter uint32 elapsed ages are wrap safe. There is no Unix/wall-clock timestamp or synchronized radio slot.
""")
    write("SECURITY_MODES.md","""
# Explicit communication modes

**Secure standalone** retains X25519 ephemeral key agreement, PSK-authenticated HMAC-SHA256 handshake, HKDF-SHA256 derivation, AES-256-GCM framing, existing binary ping/pong format and rekey behavior (including packet-count and timeout rules). It interoperates with RAQIB Node A and the existing dashboard. GPIOs, RF defines, crypto region and original radio initialization are regression checked. Secret material is not printed, included in reports or copied into MARKAZ.

**MARKAZ integration** sends plain JSON directly to MARKAZ. It uses no Node A handshake, no encrypted binary wrapper and no application MAC. Boot/sequence checks are replay/order hygiene, **not authentication**: an RF attacker can forge packets and identities or cause denial of service. LoRa CRC is corruption detection. HARRIS authentication does not authenticate RAQIB telemetry. Adding authentication to the unchanged MARKAZ JSON contract is a blocker outside this phase; do not imply that secure standalone's protection carries over.

There is no default selected communication mode and no automatic fallback. Missing, corrupt, incompatible or fingerprint-mismatched stored records lock TX and leave acquisition running. An explicit 60-second serial proposal, independently confirmed board/antenna band and successful verified Preferences write are required. Every new proposal clears the previous band acknowledgement. `link off` cancels proposals, disables TX and attempts to remove the stored selection. A failed removal is reported; after reboot an uncleared record can restore, so resolve NVS failure before relying on persistent disable.

Preferences namespace `raqib_link`, blob `mode_v1`, stores schema, mode, band, profile fingerprint and corruption checksum. It contains no keys. Profile changes invalidate the confirmed MARKAZ selection. Fingerprint/checksum are configuration safeguards, not an authenticity mechanism. Write/readback failure retains the current active mode and reports failure. Actual NVS atomicity/endurance/power-cut behavior still needs hardware testing. Software harnesses simulate storage failures and reboot; they do not prove flash durability.

Switches apply at the next main-loop boundary, abort pending direct TX where necessary and clear active secure session/handshake state, so reentering secure mode requires its original authenticated handshake. No transmission is initiated on an unconfirmed profile. A packet already on air cannot be unsent by `link off`; command service and synchronous secure radio operations also impose latency. Physical RF variant and antenna verification are operator obligations; the firmware cannot read their true band from a serial assertion.
""")
    write("CONFIGURATION_GUIDE.md","""
# Operator configuration

Production starts TX locked, while all Phase 1–4 acquisition/calibration commands remain available. Do not use the compile-only fixture or choose a guessed frequency. No hardware has been flashed by this phase.

## Existing secure pair

Verify that RAQIB and its Node A are the appropriate 433 MHz RF variants with suitable antennas and an authorized channel/power. Through the sender's newline-terminated serial console:

```text
link select secure
link band 433
link confirm
link status
```

Confirmation must occur within 60 seconds of selection. This restores the original secure radio settings and handshake. The verified selection persists after reboot. A high-band board cannot be made into a verified 433 MHz board with a software command.

## Existing live MARKAZ deployment

The workspace's disabled example cannot be used. Obtain an operator-authorized copy of the **already active** supported MARKAZ JSON profile, read-only. It must have version3, board `heltec_wifi_lora_32_V3`, test_mode=false, radio_confirmed=true, known frequency, known sensor units, exact RF parameters and stale/expected interval settings. Do not edit MARKAZ/HARRIS or generate their configuration. If no enabled external deployment exists, stop with the documented blocker.

Generate only RAQIB's `markaz_profile.h`:

```powershell
python phase5/configure_profile.py 'PATH_TO_EXISTING_ACTIVE_PROFILE.json' --interval 40 --airtime-percent 1 --jitter 0.25
```

The numbers above illustrate the tool syntax, not an approved deployment. `--interval` must equal the receiver expected interval when configured. RAQIB requires `(interval+jitter)*3+6.5 < stale_seconds`, interval1–60 s, jitter0–1 s and airtime cap0.1–1%. The generator validates RF flags/bounds and known units and copies only whitelisted nonsensitive settings. It never writes its input or any protected file. For index sound, provide the separate explicit `raqib_dbfs_index_mapping` object with `quiet_dbfs`/`strong_dbfs` in the RAQIB-side input copy; never add it to a protected receiver file. For distance, confirmed datum/range must match RAQIB commissioning.

Rebuild the sender with the pinned toolchain. A changed generated profile invalidates the old MARKAZ selection. After supervised deployment and verification of the actual high-band board/antenna/channel:

```text
link select markaz
link band 868
link confirm
link status
link preview
```

The `868` acknowledgement covers only the operator-verified high-band hardware family; the exact frequency remains the imported profile, not the text of this command. JSON mode explicitly displays no authentication/encryption. Confirm sensor units, calibration and receiver policy references independently; successful parsing cannot establish correct flood policy or sensor installation. If airtime budget blocks transmission, do not raise occupancy blindly or modify the receiver: reassess whether that unchanged deployment can support a safe RAQIB-only schedule.

## Inspection and reset

`link status` prints active mode/radio readiness, profile fingerprint, telemetry boot/next sequence, next permitted attempt, attempts/errors, estimated last airtime and MARKAZ radio parameters; secure mode additionally prints its active RF parameters. `link preview` shows the bounded JSON snapshot if compatible and monotonic; it sends no RF and consumes no sequence. With a locked/invalid profile or unchanged old source it reports that preview is unavailable.

Existing `status`/water commands, `analog status`, `sound status` and five-second `[PERF]`/`[SCHED]` diagnostics show validity, freshness, acquisition delays and faults. Phase 1/2/3 calibration instructions remain authoritative. Raw/filtered values and fault details are local diagnostics, not extra JSON fields.

`link off` disables TX, cancels proposals and removes saved mode selection. Read any NVS failure message; failure to remove a stored record means persistent disable is not guaranteed. No sensor calibration is erased by selecting/off-changing communication modes.

Offline reproduce:

```powershell
python phase5/run_validation.py
python phase5/stage_active_build.py
```

The validation runner uses the retained Windows native compiler and Node paths, performs original baseline/ZIP checks, and writes all outputs in RAQIB. Native/ESP32 compilers may require approved unrestricted execution due to the sandbox's Windows DLL relocation error. Never replace real MARKAZ parser tests with mocks. The staging command produces a synthetic active-profile build fixture only, explicitly marked DO NOT FLASH.

Firmware build command (from RAQIB), substitute sender/receiver staging paths as appropriate:

```powershell
phase3/.build/cli/arduino-cli.exe compile --config-file phase3/.build/config.yaml --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --warnings all --build-path phase5/.build/sender 01_NodeB_Sender/NodeB_Sender
```

Receiver sketch is staged in `phase5/.build/sketches/NodeA_Receiver` solely to satisfy Arduino's folder-name rule. Active-profile compile-only sender is in `phase5/.build/compile_only/NodeB_Sender`. Keep build artifacts inside RAQIB and do not run protected firmware's generators or build commands.
""")
    write("COMPATIBILITY_TESTS.md","""
# Offline compatibility evidence

All final test subprocesses returned 0. Machine-readable commands/output are in `test-results.json`, text output in `validation.log`. No RF or physical sensor tests were performed.

## Actual authoritative parser

`tests/compatibility_test.cpp` includes protected `firmware/include/input.h`, `engine.h`, `json_guard.h` and existing protected ArduinoJson headers read-only. Executable/object files are produced in RAQIB. A test-local C++17 `std::clamp` shim and standard math name import support the existing GCC5 host compiler; no production reference file is edited or replaced.

| Scenario | Verified outcome |
|---|---|
| Valid zero/nonzero/rising water | Generated JSON accepted; actual Engine gives the correct cm depth, including zero |
| Four sensors valid | Percent soil/rain and negative dBFS accepted with exact field names |
| Water invalid | Null accepted and actual engine water unavailable |
| Analog missing/fault/provisional percent | Null accepted independently; filtered ADC alternative accepted without pretending percent calibration |
| Acoustic invalid/out of range | Null accepted; dBFS and explicitly mapped index profiles tested |
| Stale fields | Serializer ages actual snapshot sources and sends null; actual Engine source freshness expires |
| Filter delay | Irregular water/ADC samples retain actual oldest ages; packet source time includes those ages |
| Transport delay | Additional age transmitted; fields stale at expected arrival become null |
| Distance profile | Correct datum yields one receiver conversion; above-datum distance becomes null |
| Wrong units | Actual parser rejects negative dBFS supplied to index profile |
| Out-of-range values | Serializer converts invalid values to null rather than fabricated bounds |
| Malformed / oversized | Actual guard rejects missing fields, duplicates, array and 256-byte malformed input; bounded writer refuses insufficient capacity |
| Replay/old boot | Actual SourceGuard rejects duplicates and retired epochs |
| Seq exhaustion/reboot | UINT32_MAX accepted once; no same-boot wrap; new identity accepted and resets history |
| Timer rollover | 64-bit source timestamps beyond uint32 range accepted; Phase 4 rollover regressions pass |
| RF mismatch | Invalid frequency, unknown/disabled profile and wrong hardware-band selection refused |
| Simulated failure pacing | Airtime/attempt gate preserves quiet interval and consumed attempts; no immediate retry |

`tests/modes_test.cpp` compiles the **actual** `link_runtime.h` command/load code with test-only Serial, RNG and Preferences stubs. It verifies missing/wrong bands, expired proposal, successful secure/direct selection, persistence/restoration, corrupt records, changed profile fingerprint, storage open/write failure, explicit off and no implicit downgrade. It does not run an SX1262 state-machine or real NVS hardware. SPI/DIO1 timing, failed TX completion and physical mode switching remain hardware checklist items.

`tests/test_profile.py` verifies rejection of the actual disabled reference without writing the output header, whitelist/no-secret-copy behavior, fingerprint consistency, wrong frequency/BW/units/types/power/interval/freshness, datum/index mapping requirements. Synthetic enabled profiles are test fixtures only. No active MARKAZ deployment is claimed.

## Regression coverage

Phase 1 native acquisition scenarios and actual calibration-command/Preferences harness pass; eight Python invariant/dashboard tests pass, including SHA-256 crypto/radio invariants, GPIOs, packet offsets, invalid sentinels and scope. Phase 2 analog filtering/calibration/fault/recovery native tests plus three Python dashboard cases pass. Phase 3 acoustic 250/500 ms DSP, faults/calibration native tests plus two Python dashboard cases pass. Phase 4 schedules, stalls, snapshots, stale detection and wrap tests pass. All three embedded dashboard JavaScript suites pass.

Both production sketches and a synthetic active-profile sender compile with core3.3.12/RadioLib8.0.0; see RESULTS for byte counts. Secure algorithm/framing compatibility is validated by unchanged-region hashes and existing tests, not a physical encrypted exchange. Native parser/mode fixtures contain no cryptographic credentials. Staged firmware retains the original secure implementation locally; no keys are printed in logs or reports.

## Integrity evidence

Original per-file baseline: `phase1/baseline_hashes.json`. `run_validation.py` enumerates every protected file including hidden paths, compares exact path sets (detecting additions/deletions), compares SHA-256 bytes, and cross-checks the original `sentine-master.zip`. It never writes to the protected tree and does not invoke its build tools. All 3,134 protected files matched before implementation and before/after final test execution. `integrity.json` stores results. The separate preexisting internal MANIFEST `.gitignore` inconsistency already exists in the original ZIP; no reference repair is authorized or performed.
""")
    write("HARDWARE_TEST_CHECKLIST.md","""
# Hardware and RF commissioning — not performed

These are remaining supervised requirements, not reported test results. No unattended flashing or live operational test traffic is authorized by the offline validation result.

- Establish an already enabled MARKAZ deployment and its exact active radio/configuration evidence. The supplied disabled reference cannot receive. Do not edit MARKAZ/HARRIS to resolve this blocker.
- Verify actual Heltec ESP32-S3 board RF variant, 433 versus high-band matching network, antenna tuning/load, supply, local permitted frequency/power/EIRP/channel use. Software band acknowledgement cannot detect incompatible RF hardware.
- Verify existing GPIO wiring: water TRIG4/ECHO5 with safe ESP32-S3 input voltage conversion, rain AO2, soil AO3 with <=3.3 V inputs, INMP441 BCLK6/WS7/DIN41, and unchanged Heltec radio/OLED assignments.
- Repeat first boot locked, secure/direct selection, missing/wrong band, expired confirmation, NVS write/remove failures and power-cut/reboot persistence tests. Ensure no RF emission before successful confirmation and no automatic downgrade.
- Complete Phase 1 mounting calibration, empty terrain, stable/gradual/rapid rise, isolated echo, disconnected/out-of-range sensor and recovery checks. Confirm secure invalid sentinel versus zero and direct null versus zero in the real receiver display/log.
- Complete independent rain/soil endpoint commissioning, rail/floating/disconnect behavior, spikes, real changes and reboot persistence. Match MARKAZ rain references/polarity to actual selected units. Relative plate wetness is not rainfall intensity; soil percent is not VWC.
- Validate I2S signal alignment, actual digital dBFS scale, silence/clipping/noise, DMA overrun/recovery and physical acoustic correlation. If using index, validate quiet/strong mapping and receiver reference endpoints. No dB SPL or rainfall estimate is established.
- Measure main-loop/service gaps and ultrasonic trigger interval during radio init, async start/finish/timeout, mode switches and flash commits. Measure worker stack high-water marks, heap and DMA behavior; verify the assumed <=60 ms retained audio queue and 20 ms TX setup allowance. Increase conservative timing margins on RAQIB if measurements exceed assumptions.
- Verify direct generated frame bytes/length/no NUL, exact RF parameters, actual time on air, per-attempt sequence/age, receive-side stale policy and calibration/datum epoch reset. Test cadence versus occupancy for maximum realistic payload; avoid forced reboot traffic bypassing uptime-only quiet state.
- In an isolated RF bench setup, verify DIO1 TX_DONE, disconnected/failed radio, bounded abort, no retry flood, reconnection and acquisition continuation. TX completion alone is not receive ACK.
- Revalidate original secure Node A handshake, authenticated exchange, encrypted telemetry/pong and packet-limit/timeout rekey on the proper RF variant. Direct JSON must not require Node A or expose secret material.
- Exercise half-duplex collisions, lost packets, competing nodes, repeated reboot and MARKAZ↔HARRIS hello/ACK/heartbeat/warning activity. Observe warning latency/TTL/expiry and held-warning recovery without changing protected firmware. No guaranteed warning delivery follows from offline tests.
- Clarify acceptable end-to-end detection/warning latency, sensor reference thresholds, real active interval/stale budget, permitted aggregate occupancy, number of RAQIB nodes, physical mounting datum and required treatment of RF forgery. If unchanged MARKAZ cannot support those requirements, record the blocker rather than modifying it.

Readiness: software validation completed; active deployment profile and physical/RF validation pending. Phase 6 was not implemented or authorized by this checklist.
""")
    manifest=dict(builds=builds,modified_existing=changed,validation_subprocesses=len(tests),
                  toolchain=dict(esp32="3.3.12",radiolib="8.0.0",fqbn="esp32:esp32:heltec_wifi_lora_32_V3"),
                  hardware_validated=False,live_profile_confirmed=False)
    (HERE/"build-manifest.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")
    print("Wrote all eight Phase 5 reports and build manifest from passing artifacts.")

if __name__=="__main__":main()
