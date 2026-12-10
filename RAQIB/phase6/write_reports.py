"""Build the eight requested readiness reports from offline evidence."""
from pathlib import Path
import hashlib
import json
import re
import sys
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
def write(name,text):(HERE/name).write_text(text.strip()+"\n",encoding="utf-8")
def main():
    results=json.loads((HERE/"test-results.json").read_text())
    assert len(results)==19 and all(r["returncode"]==0 for r in results)
    builds=[]
    for target in ("sender","receiver"):
        log=(HERE/(target+"-build.log")).read_text(encoding="utf-8-sig")
        flash=re.search(r"Sketch uses (\d+) bytes",log);ram=re.search(r"Global variables use (\d+) bytes",log)
        assert flash and ram and "error:" not in log
        builds.append(dict(target=target,program_bytes=int(flash[1]),static_ram_bytes=int(ram[1])))
    inventory=json.loads((HERE/"integrity.json").read_text())
    assert inventory["after_tests"]["pass_integrity"]
    write("RESULTS.md","""
# Phase 6 — integration readiness closure

Date: 2026-12-10. Offline validation is complete. **Physical integration is not demonstrated and live MARKAZ mode is not commissioned.** No hardware was flashed, no live RF packet was sent and no unconfirmed profile was activated.

## Completed work

- Reinvestigated the authoritative MARKAZ package, configuration generator/validation, interface documentation, firmware parser/engine/snapshot/alert logic, example profiles, original build reports and HARRIS interface. Read-only project documentation/configuration inventory: 11 files, recorded in `deployment-evidence.json`; source files were also inspected. No active local/private/generated profile exists. Prior live build reports explicitly used synthetic settings.
- Added `tests/end_to_end.cpp`: production RAQIB serializer → actual unchanged MARKAZ parser → actual SourceGuard → actual Engine normalization/trend/ETA/hysteresis → unchanged MARKAZ snapshot and alert generation/codec. All 15 named sequence scenarios passed. No production sensor value or policy threshold was assumed from a fixture.
- Exercised the actual `sendHaris()` function extracted verbatim from protected `firmware/src/main.cpp`; extraction SHA-256 is in `extracted-code.json`. Only the clock, radio transport, environment globals and HMAC backend are host adapters. The unchanged alert encoder/decoder uses actual HMAC-SHA256 through Windows CNG; the adapter passed the RFC4231 case-1 known-answer test. No production key was loaded or reported.
- Reran every Phase 1–5 automated suite, including secure-region/GPIO/radio/binary invariants, acquisition/calibration, analog/audio faults, scheduling, dashboards, real parser and actual link-command/persisted-selection tests. All passed. Nineteen recorded subprocess invocations passed; these are compile/run/suite invocations, not a count of individual assertions.
- Compiled production sender and unchanged receiver for `esp32:esp32:heltec_wifi_lora_32_V3`, Arduino ESP32 core3.3.12/RadioLib8.0.0. Sender: **479,596 program bytes /29,512 static RAM**. Receiver: **411,016 /26,384**. Both equal Phase 5. Existing sender `getI32LE` unused-helper warning remains; no suppression or functionality removal. Receiver has no sketch warning. Logs are retained.
- Reviewed async completion, busy/timeout handling, source age, ultrasonic delays, channel occupancy and HARRIS scheduling. Findings and unmeasured assumptions are in KNOWN_LIMITATIONS.md. This phase made no production firmware changes; validated Phase 5 code remains intact.

## Protected integrity and scope

All **3,134** protected files matched the original Phase 1 per-file SHA-256 baseline and original `sentine-master.zip`, before work and after tests. Added/deleted/modified files: **0/0/0**. Exact directory inventory also matches the original ZIP: **653 directories**, including the outer protected directory; no added or missing directories, including empty directories. A final closure check is recorded in `integrity.json`.

All new work is under RAQIB `phase6`: the eight requested reports; `investigate.py`, `run_tests.py`, `write_reports.py`, `closure_check.py`; `tests/end_to_end.cpp` and the host-only `tests/mbedtls/md.h` CNG adapter; deployment, extraction, test, build and integrity JSON evidence; logs; and `.build` artifacts. `file-manifest.json` inventories hashes of deliverables and production source inputs. MARKAZ/HARRIS source, configs, dependencies, dashboards and directory contents were not modified. Earlier reports and tests were not rewritten. No production RAQIB source changed in Phase 6.

## Remaining blockers and next controlled step

The reference receiver is disabled/unconfirmed, with no selected frequency and unknown units. RAQIB cannot turn it into an enabled deployment under the read-only constraint. Obtain an authoritative, already active external MARKAZ profile and threshold/reference agreement, or report the integration blocker. Do not run protected configure/flash/start scripts as a workaround.

The supervised test requires verified RF variants/antennas and an authorized isolated channel, safe sensor wiring/voltage levels, measured calibration references and water datum, matching interval/freshness policy, an already configured MARKAZ and compatible HARRIS peer, test logging/instrumentation and an operator at the bench. HARRIS reference firmware confirms receipt only, not display, voice, camera or barrier execution.

See [readiness gates](INTEGRATION_READINESS.md), [developer questionnaire](MARKAZ_DEVELOPER_QUESTIONS.md), [bench procedure](BENCH_TEST_PROCEDURE.md) and [flashing/configuration](FLASHING_AND_CONFIGURATION.md). Offline preparation is complete; hardware/RF validation and field approval remain outstanding. No later phase was started.
""")
    write("DEPLOYMENT_REQUIREMENTS.md","""
# Deployment configuration findings

The only supplied operator-style configuration is protected `config/example.json`. Protected `config/local.json`, `config/private.json` and `firmware/include/local_config.h` are absent. `VALIDATION.md` explicitly describes its successful live firmware build as using synthetic radio/network/sensor settings. Build logs, examples, test database and synthetic tests are not evidence of active deployment. `deployment-evidence.json` records file hashes and safe whitelisted configuration values, without credentials.

| Parameter | Available authoritative evidence | Deployment status |
|---|---|---|
| Radio enabled | example radio_confirmed=false; fallback RADIO_ENABLED=false | Disabled/unconfirmed |
| Frequency | example null; fallback 868 MHz | No selected live frequency |
| BW/SF/CR | example125 kHz /7 /4/5 | Example only |
| Sync/preamble | example0x12 (8-bit RadioLib) /8 symbols | Example only |
| CRC/IQ/header | example CRC=true, invert_iq=false; firmware explicit header | Exact live flags need confirmation |
| Power/TCXO/switch | example+5 dBm; firmware TCXO1.8 V, DIO2 switch | Deployment power/variant unconfirmed |
| Sensor units | humidity/raindrop/water_level/rain_sound all unknown | Cannot commission conversions |
| Interval/stale | expected interval null; stale90 s | No confirmed cadence |
| HARRIS | example disabled | No demonstrated alert peer |

Protected software supports frequency863–928 MHz subject to real RF hardware, BW125/250/500, SF5–12, CR4/5–4/8, preamble6–65535, sync0–255 and power−9..+14 dBm. These bounds do not authorize a frequency/power or establish antenna compatibility. Original secure standalone is still 433.920 MHz/BW500/SF6/CR4/5/sync0x12/preamble8/+5 dBm. A 433 front-end cannot be assumed suitable for high-band MARKAZ.

## Contract that is established

One flat JSON object <=255 bytes; required `humidity`, `raindrop`, `water_level`, `rain_sound`, each numeric in configured unit range or null. Soil/rain: ADC0–4095 or relative percent0–100; water: depth cm0–400 or distance cm with datum/range; sound: dBFS−120..0 or explicit index0–100. RAQIB refuses Unknown-unit direct profiles even though MARKAZ can store unknown-unit raw input. No rainfall mm/h, soil VWC or dB SPL is inferred.

RAQIB always supplies boot, sequence, source ms and age_ms. Same boot needs strictly increasing seq and source ms; metadata cannot downgrade to bare JSON. MARKAZ retains eight retired IDs and clears history on new source epoch. Packet age must be <= configured stale limit. Local RAQIB latest-source limits are water1000 ms, ADC1500 ms and sound1000 ms, independent of receiver aggregate stale timeout.

`phase5/configure_profile.py` accepts only a confirmed supported live profile, exact expected cadence when specified, interval1–60 s, jitter0–1 s, cap0.1–1%, and `(interval+jitter)*3+6.5 < stale_seconds`. Runtime additionally blocks a packet if actual airtime cannot sustain that cadence. Existing receiver policy may be stricter, especially with HARRIS enabled. Do not invent faster RF settings or change receiver stale policy to pass.

## Confirm before bench transmission

Obtain a sanitized copy/hash/version of the already active receiver profile and confirmation it matches the actual firmware, all RF flags and physical variant/antenna, accepted sensor units and reference polarity, mounting datum/overflow/hazard thresholds and hysteresis/recovery policy, acoustic aggregation/reference requirements, cadence/stale and permitted occupancy, enabled HARRIS peer and its expected warning latency. No credentials or HARRIS key should be requested in this chat or placed in reports.

The RAQIB 500 ms DC-removed dBFS window differs from the interface document's suggested one-second RMS. The unchanged parser/engine cannot inspect window duration and accepted the 500 ms output offline; whether the deployment specifically requires one second remains an agreement question, not a demonstrated production match. Do not silently change acoustic acquisition in this readiness phase.
""")
    write("MARKAZ_DEVELOPER_QUESTIONS.md","""
# Information required from the MARKAZ developer

Please supply a sanitized, versioned description of the **already active** deployment, not the example or synthetic build profile. Do not include Wi-Fi/MQTT credentials, private configuration, keys or signatures derived from production keys.

1. Does an enabled live MARKAZ deployment currently exist? Which firmware/config ID and public profile hash is actually on the board? The supplied package has no local profile and radio is disabled. If no external enabled deployment exists, this is a blocker under the read-only constraint.
2. Confirm exact MHz, BW kHz, SF, CR denominator, RadioLib 8-bit sync word, preamble symbols, CRC, IQ inversion, explicit header, TX dBm, TCXO and RF-switch expectations; identify all boards' actual RF variants, antennas and approved site/channel/occupancy constraints.
3. Which units are active for each of humidity, raindrop, water_level and rain_sound? Provide rain dry/wet reference values and direction, sound quiet/strong references and any index mapping. Are RAQIB's confirmed relative soil/plate percentages accepted? No VWC, mm/h or dB SPL is available.
4. Is water input depth or distance? Confirm reference zero, mounting datum, accepted distance envelope, warning/high/urgent/overflow depths, history duration, recovery time/hysteresis and ETA policy. Can controlled bench thresholds be tested without any receiver modification, or must tests use its existing installed thresholds?
5. Is the documented one-second audio RMS a hard requirement or a suggested contract? RAQIB currently reports DC-removed 500 ms dBFS windows. Confirm whether those values and calibration references are compatible.
6. Confirm expected telemetry interval, stale timeout, allowed jitter, channel occupancy, number of tolerated lost frames and maximum acceptable detection-to-warning delay. What packet lengths/RF settings were validated? Is the selected profile sustainable with RAQIB's airtime gate and HARRIS status cap?
7. Is one RAQIB transmitter expected per MARKAZ? The existing global SourceGuard retires boot IDs when another identity appears; alternating multiple independent RAQIB nodes is not a supported multiplexing contract. A required multi-source deployment may be a blocker.
8. Confirm per-field null acceptance, held-warning behavior, source-clock/epoch semantics and the desired operator response to a fresh all-null packet versus total communication loss. Are these fault distinctions sufficient for supervised integration?
9. Is HARRIS enabled and already paired? What hardware/application receives status, which challenge/heartbeat/TTL/recovery timings apply, and which observations distinguish receipt from display/voice execution? The included Heltec link diagnostic reports displayed=false/played=false and has no actuator/audio/display implementation.
10. Who will supervise the isolated bench test, log MARKAZ reception/alerts, observe actual HARRIS output and sign off voltage, RF timing, range/collision/loss and fault/recovery results? Which residual unauthenticated RAQIB-JSON risks are accepted for this controlled test?

All changes remain on RAQIB. If the requested live behavior would require changing protected MARKAZ/HARRIS code/configuration, record it as a blocker.
""")
    write("END_TO_END_TESTS.md","""
# End-to-end offline evidence

Run `python -B phase6/run_tests.py` from RAQIB. It writes only inside RAQIB, includes protected headers read-only and does not invoke protected generators/builds/services. `test-results.json` contains all 19 successful subprocess invocations; `validation.log` contains named scenario results.

## Validation layers

1. Phase 1–5 regression: native sensor/calibration/schedule logic; Python/JS dashboard checks; unchanged crypto/radio/binary/GPIO hashes; actual serial link-command and simulated Preferences failures; default locked profile; synthetic profile/import validation and bounded JSON.
2. New pipeline: production serializer → unchanged `input.h`/`json_guard.h`/SourceGuard → unchanged `engine.h` → unchanged `snapshot.h`. Synthetic sensor snapshots model faults explicitly; they do not prove a disconnected physical sensor can always be detected.
3. Alert generation: exact `sendHaris()` extracted from protected `main.cpp`, with host clock/global/radio adapters. Actual `haris_protocol.h` constructs, signs and decodes the frame. Test-only `mbedtls/md.h` uses Windows CNG HMAC-SHA256, checked against RFC4231 case1. This exercises actual canonical/JSON/MAC logic, not the ESP32 mbedTLS binary or a physical SX1262/HARRIS application. No production key is used or printed.

Synthetic fixture: percent soil/rain, depth cm, dBFS; rain references0/100, sound−80/−20 dBFS, hazard thresholds20/30/40/50 cm, receiver stale180 s, nominal sample cadence30 s, 120 s minimum trend history and 60 s recovery. These are **not deployment settings**, are never imported into production and do not unlock MARKAZ mode. Telemetry filter age in this fixture is1000 ms because soil is the oldest contributor.

| Sequence | Actual verified result |
|---|---|
| Dry, empty terrain | Numeric depth0 accepted, MONITORING; plate wetness0 and dry_like |
| Threshold transitions | 10/20/30/40/50 cm produce MONITORING/WARNING/HIGH_WARNING/URGENT/OVERFLOW before any fitted ETA can dominate |
| Stable water | Seven samples over180 s, level10, zero slope, no_sustained_rise and no fabricated ETA |
| Slow rise | 10→16 cm over180 s, slope2 cm/min, conditional ETA17 min to50 cm |
| Rapid rise | 10→34 cm over180 s, slope8 cm/min, ETA2 min, URGENT |
| Overflow | Measured50 cm gives threshold_reached, ETA0, OVERFLOW |
| Sensor fault/disconnection model | Water/rain/audio fault fields null; valid soil remains65; packet accepted; water unavailable and preceding OVERFLOW held, fresh=false |
| Invalid calibration | Confirmed flags false produce null percentages/depth; warning held; no valid zero |
| Stale source readings | Sensor latest stamps expired locally → null; packet accepted as a fault observation, not fresh zero water |
| Missing telemetry/interruption | Aggregate source expires; water=raqib_stale, previous overflow held and fresh=false |
| Duplicate | Unchanged SourceGuard rejects same boot/seq/ms |
| Out-of-order | Older prior packet rejected after a newer accepted sample; no history rewrite |
| RAQIB reboot | New boot accepted; history starts at one point; prior overflow remains held pending evidence |
| Interruption recovery | Sustained fresh stable low readings through history+recovery interval clear held warning to MONITORING |
| Falling water/hysteresis | Slope−2 cm/min, falling_level, sustained lower evidence clears held warning; no negative ETA |

Analog normalization also verifies50% wetness and sound activity index≈66.667 from−40 dBFS and the synthetic references. The actual snapshot keeps rainfall_mm_h null and field_deployment_approved=false.

## Faults: individual null versus packet rejection

All four required names must be present. A JSON null is accepted independently, preserves other usable measurements and makes only that source unavailable; null water clears trend and prevents a valid zero depth. A fresh all-null observation is possible, but alert.fresh is false when water is invalid. The generic link-fresh flag can still be true; it must not be mistaken for valid water.

Missing required key, malformed JSON, wrong type/units or an out-of-range numeric value rejects the **entire packet**. Tests explicitly submit missing raindrop and numeric water−1. The serializer maps source faults to null so these errors are not generated from normal invalid sensor states. Rejected/duplicate packets do not refresh accepted-source age; silence eventually goes stale.

## Alert tests and limits

Actual sendHaris generated and actual codec verified: fresh MONITORING (100 mm, TTL179000 ms from remaining source lifetime), held stale/fault OVERFLOW (level/ETA−1, voice sensor_fault), and fresh OVERFLOW (500 mm, ETA0 s). The harness verifies IRQ-busy inhibition, >=250 ms post-receive gap, simulated next-TX quiet slot, expired hello inhibition, transport failure/error counting and tampered-frame rejection. A successful send leaves ACK/display/playback unconfirmed.

This goes beyond parser-only compatibility: real prediction, normalization, warning retention and alert construction were exercised. It does not run the full embedded main loop, ISR/SPI driver, network broker/server, physical challenge exchange, HARRIS replay receiver or output devices. Actual RF time, MAC execution timing, collisions, receipt, display and voice remain unvalidated. Initial host compilation reported a duplicate NOMINMAX macro; the host adapter was corrected and the full final suite passed with -Wall -Wextra -Werror.
""")
    write("KNOWN_LIMITATIONS.md","""
# Remaining limits and radio/timing review

## Deployment and security

No confirmed active MARKAZ profile exists; production direct mode stays locked. Synthetic fixtures and previous synthetic live build logs prove compilation/processing only. A receiver that is disabled cannot be activated solely by RAQIB, under the protected read-only requirement. Thresholds, units, datum, references, acoustic window agreement and accepted warning latency are uncommissioned.

Plain RAQIB→MARKAZ JSON is unauthenticated and unencrypted. Sequence/boot checks are ordering hygiene, not identity proof. HARRIS HMAC does not authenticate RAQIB measurements. The original secure Node A mode remains separate and regression verified; no physical secure exchange was performed.

The single global SourceGuard is not an independent multi-node registry. Alternating multiple RAQIB boot IDs can retire legitimate sources. Do not claim multi-transmitter integration without a compatible unchanged deployment contract. The included HARRIS link diagnostic has no real display/voice/camera/barrier outputs; receipt does not prove execution.

## Phase 5 asynchronous radio path, inspected unchanged

| Path | Existing behavior | Hardware-dependent limit |
|---|---|---|
| Mode application | Explicit saved selection; no auto fallback; old direct TX finished/stopped, session/handshake reset | A packet already on air cannot be unsent; secure synchronous calls may delay switching |
| Radio init | Correct profile/band gating; TCXO1.8 V, DIO2 RF switch, explicit header, CRC/IQ; retry no faster than2 s | begin/SPI/BUSY/configuration are synchronous; actual latency not measured |
| TX initiation | Static packet buffer retained; startTransmit, no concurrent next packet | Start/BUSY/SPI may block inside driver; async does not imply every call is nonblocking |
| Completion | Polls DIO1; reads raw SX1262 TX_DONE; finishTransmit; counts missing-DONE/finish errors | No sender DIO1 ISR or captured completion time; DIO1 wiring, stale IRQ and BUSY failures require bench testing |
| Timeout | Estimated packet airtime+500 ms deadline; finish attempted on next service; no immediate retry | Cooperative deadline: a delayed main loop or flash write can postpone checking/abort; not a hard real-time500 ms bound |
| Failed start | Error count, finish/standby cleanup, consumed sequence and occupancy interval | Failed cleanup does not automatically prove radio recovery; next scheduled start may fail again; no automatic fallback/rekey to JSON |
| Acquisition | Services run between direct TX polls; ADC/I2S tasks independent; ultrasonic nominal100 ms | pulseIn echo wait, SPI, NVS and serial replies can stall main-task ultrasonic triggers; no measured maximum gap |
| Buffer/source age | Snapshot copied and re-aged; actual retained water/ADC sample ages; acoustic500 ms +60 ms DMA allowance | The 60 ms queue assumption and20 ms setup allowance require measurements under load |
| Transport age | Worst-case255-byte LoRa airtime +20 ms included in age_ms; stale-at-arrival sources null | Preview excludes that allowance; SPI/CPU delays beyond margin can understate arrival age; instrument before sign-off |

An all-null packet can be newly observed and accepted without valid water. The shared source time is the oldest contributing sensor/filter start, not a water-only center timestamp. Changes in the oldest contributor can conservatively delay sends or bias fitted timing slightly; the serializer suppresses non-increasing source times. This limitation follows from MARKAZ's single shared timestamp. Real acquisition/aggregation latency needs measurement.

## Occupancy and HARRIS coexistence

Direct RAQIB pacing reserves at least max(configured interval, ceil(air_ms*100/cap)+20) plus configured jitter, cap0.1–1%. An actual packet whose required spacing exceeds the nominal interval is blocked. Failures consume sequence and quiet time. Quiet state survives in-process mode switches but not power cycles. Repeated reboot traffic is not a persistent duty-cycle accounting solution.

No shared slots or collision avoidance guarantee exists. MARKAZ is half duplex and cannot receive while sending HARRIS alerts; RAQIB can collide with hello/ACK/urgent status traffic. MARKAZ's >=250 ms RX gap, own airtime cap, valid180 s hello window,30–180 s heartbeat plus jitter and remaining-source TTL constrain warning timing. The integration harness substitutes a next-TX slot, not a physical airtime measurement. Range, aggregate multi-node occupancy and worst-case warning delivery remain unknown.

## Sensor and test boundaries

Floating unplugged analog inputs and some disconnected microphone patterns can look plausible; software cannot reliably detect every unplugged sensor. Rail/ADC/quality flags detect particular abnormal states, not universal physical continuity. HC-SR04 surface/temperature/wind/foam effects and environmental suitability require physical checks. Relative plate percent is not mm/h, soil percent is not VWC, and dBFS is not dB SPL.

The HMAC backend adapter tests real HMAC through Windows CNG with a known-answer vector; it does not execute ESP32 mbedTLS or actual HARRIS hardware. Synthetic thresholds/mounting/units are not site approval. No full MQTT/browser/network end-to-end test or physical timing measurement is claimed by this phase. Previous protected validation documents describe their own earlier tests, not new results here.

Static RAM excludes runtime heap/stack/DMA usage. The existing unused getI32LE helper warning remains; it was not removed from the protected secure region. No production firmware change was needed for the feasible offline readiness work.
""")
    write("FLASHING_AND_CONFIGURATION.md",r"""
# Supervised RAQIB flashing and configuration

These are operator instructions, not actions performed by this phase. Work from `D:OUEDESP32_LoRa_ProjectESP32_LoRa_Project`. Never flash MARKAZ/HARRIS or run their setup/configure/flash scripts. Obtain the external already active receiver profile before direct RF work.

## Before power or upload

Identify the exact physical board, correct RF variant/load/antenna, authorized isolated test channel, actual USB COM port and existing NVS state. Flashing normally preserves Preferences: an earlier valid secure/direct selection can restore and transmit at boot. **Do not assume a newly flashed production image guarantees no RF if NVS already contains a confirmed selection.** Use an isolated RF setup appropriate for that board before power-up; with an operator present issue `link off` and verify clearing succeeded. Do not use uncontrolled restarts as an RF test.

Close serial monitors. Choose the COM port for the RAQIB board. The examples below use `$raqibPort` which the operator must set to the actual port. No erase-all-flash procedure is required or authorized by this guide.

## Build and manually upload RAQIB

```powershell
$raqibCli = '.\phase3\.build\cli\arduino-cli.exe'
$raqibConfig = '.\phase3\.build\config.yaml'
# Set this to the identified RAQIB USB port, not a guessed port:
$raqibPort = 'REPLACE_WITH_ACTUAL_COM_PORT'
& $raqibCli compile --config-file $raqibConfig --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --warnings all --build-path .\phase6\.build\sender .\01_NodeB_Sender\NodeB_Sender
# Supervised manual step only, after the isolated RF/electrical preflight:
& $raqibCli upload --config-file $raqibConfig --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --port $raqibPort --input-dir .\phase6\.build\sender .\01_NodeB_Sender\NodeB_Sender
& $raqibCli monitor --config-file $raqibConfig --port $raqibPort --config baudrate=115200
```

CLI upload/monitor flags were verified against the retained CLI help; upload was not executed. Use Arduino Serial Monitor at115200 baud with newline line ending if preferred. If bootloader entry fails, the operator may use the physical BOOT/RESET sequence for this exact board and reidentify the enumerated COM port. Do not mix up receiver/Markaz USB devices. Receiver firmware is compiled/staged at `phase5/.build/sketches/NodeA_Receiver`; use only with the intended original secure pair. Never flash `phase5/.build/compile_only` synthetic fixtures.

## Exact current serial commands

| Purpose | Implemented command |
|---|---|
| Water diagnostics | `status` |
| Propose measured mounting height | `mount <cm>` then `confirm` within60 s |
| Toggle ultrasonic enabled | `u` (inspect status after each toggle) |
| Analog diagnostics | `analog rain status`, `analog soil status` |
| Rain endpoints | `analog rain set falling <DRY_ADC> <WET_ADC>` or `rising`, then `analog rain confirm` within60 s |
| Soil endpoints | `analog soil set falling <DRY_ADC> <WET_ADC>` or `rising`, then `analog soil confirm` |
| Analog provisional reset | `analog rain reset` then `analog rain confirm`; same for soil |
| Microphone diagnostics | `mic status` |
| Quiet-floor capture | `mic calibrate`, wait for ready according to `mic status`, then `mic confirm` |
| Microphone reset | `mic reset` then `mic confirm` |
| Link diagnostics / local JSON | `link status`, `link preview` |
| Disable transmission | `link off` |

Angle-bracket parameters are placeholders: replace with measured values, without angle brackets. Endpoint polarity must match dry-to-wet direction and accepted minimum span; rejected proposals must not be confirmed. Analog reset deliberately restores provisional defaults, not a newly confirmed physical calibration. Water legacy `b` calibration is disabled. Calibration commands are independent from link-mode confirmation.

Correction to earlier guide wording: current code implements **`mic status`**, not `sound status`, and **`analog rain status` /`analog soil status`**, not bare `analog status`. This guide extracts commands from current sender/runtime code.

## Explicit modes

For the original verified433 MHz secure pair, in an authorized isolated setup:

```text
link select secure
link band 433
link confirm
link status
```

For an already active confirmed high-band MARKAZ deployment: copy its sanitized public profile into a RAQIB-side file, then run the Phase5 generator (this writes only RAQIB's header), rebuild the production sender and perform the supervised upload. Use the exact receiver interval, not the illustrative value:

```powershell
python -B phase5/configure_profile.py 'PATH_TO_SANITIZED_ACTIVE_PROFILE.json' --interval RECEIVER_INTERVAL_SECONDS --airtime-percent VERIFIED_CAP --jitter VERIFIED_JITTER_SECONDS
```

After confirming correct hardware/antenna/actual profile/channel:

```text
link select markaz
link band 868
link confirm
link status
link preview
```

The `868` command acknowledges a verified high-band hardware family; exact MHz comes from the imported profile. The supplied disabled example must be refused. Every new selection clears band acknowledgement; confirmation expires60 s after selection. A changed generated fingerprint invalidates saved MARKAZ selection. No auto-downgrade occurs. `link off` failure to clear NVS is explicitly reported and means stored selection might restore after reboot.

OLED distinguishes MARKAZ JSON/no authentication, secure encrypted binary and TX LOCKED. `TX DONE` means local radio completion, never delivery ACK. Inspect attempts/errors/next_ms/air_ms and `[PERF]`/`[SCHED]` age, validity, loop/radio durations and missed ultrasonic slots. Preview sends no packet and consumes no sequence; it omits runtime transport age and may differ in validity from the arrival-aged frame.
""")
    write("BENCH_TEST_PROCEDURE.md","""
# Controlled bench integration procedure

Status: NOT EXECUTED. Use a supervised isolated test rig, never a live warning/traffic/barrier system. Record operator/date, board serial/revision/RF band, firmware image hash, source/config ID, sanitized profile hash, antenna/load, supplies, calibration references, instruments and full timestamped logs without keys. Do not alter or flash the protected receiver/application. Pause direct testing if no compatible already active receiver/peer exists.

## Wiring and electrical preflight

| Connection | Current RAQIB assignment | Required preflight |
|---|---|---|
| HC-SR04 | TRIG GPIO4, ECHO GPIO5 | Sensor supply per actual module; common GND; divide/level-shift nominal5 V Echo before ESP32 |
| MH-RD rain AO | GPIO2 | AO, not DO; verify supply/maximum AO and attenuation range |
| Soil AO | GPIO3 | Verify voltage, polarity and GPIO3 boot-strapping behavior across power cycles |
| INMP441 | BCLK6, WS7, SD41, left slot | Verify3.3 V module supply and left-channel selection against actual microphone board |
| Radio internal | NSS8/SCK9/MOSI10/MISO11/RST12/BUSY13/DIO1=14 | Do not reassign; inspect actual V3 schematic |
| OLED internal | SDA17/SCL18/reset21, power36 active low | Preserve existing wiring; verify display works |

For Echo, one possible divider is Echo →10 kΩ →GPIO5 junction →15 kΩ →GND: nominal Vjunction=5*15/(10+15)=3.0 V. This is a design example, not a validated installed circuit. Check actual Echo high/supply maximum, resistor tolerance, pulse edges and input thresholds with the correct ESP32-S3/module documentation; measure before connecting GPIO5. Do not feed5 V directly to the ESP32. Verify TRIG recognition at the ESP32 logic level on the actual HC-SR04 variant, adding appropriate level conversion if required. Keep power off while changing sensor connections.

ADC is explicitly configured12-bit and ADC_ATTEN_DB_12 in current source. Attenuation does not make a5 V AO input safe, nor guarantee accurate readings at a rail. Measure AO in dry/wet/reset/TX states and validate usable range. Use manufacturer revision-specific pinout/RF/voltage documentation: [Heltec WiFi LoRa32 resources](https://docs.heltec.org/en/node/esp32/wifi_lora_32/index.html) and [Espressif ADC reference](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html). The Heltec overview covers multiple revisions; do not substitute V4 wiring for V3. Current production source and pinned SDK configuration determine software settings.

## Ordered tests and acceptance criteria

| Step | Operator action | Expected result / pass criterion |
|---|---|---|
| 1. Pre-power gate | Verify electrical levels, board variant, load/antenna, authorized shielded/channel setup and previous NVS state | Signed preflight; no exposed5 V GPIO; no unintended operational RF. Stop if any item is unknown |
| 2. Build/flash | Follow FLASHING_AND_CONFIGURATION; operator uploads only RAQIB | Correct ESP32-S3 image and hash; no protected changes; USB115200/newline works |
| 3. Lock/off | In RF isolation issue `link off`, then `link status`; reboot under observation | TX disabled and NVS removal success; after reboot no valid selection restores. RF analyzer confirms no packets; acquisition/diagnostics continue |
| 4. Incomplete profile | Attempt explicit MARKAZ selection with shipped locked profile | Confirmation refused; no TX, no secure fallback. Validity/status diagnostics still work |
| 5. Water calibration | Measure mounting height; `mount <cm>`, `confirm`, `status`; reboot | Confirmed height restored, no first-echo autocalibration; warmup samples collected before valid depth |
| 6. Analog calibration | Record dry/wet ADC endpoints independently, choose actual rising/falling polarity, set/confirm rain and soil | Correct independent confirmed/provisional labels, percent direction/bounds, persistence; invalid endpoint/polarity rejected |
| 7. Audio | `mic status`, quiet `mic calibrate`, wait ready, `mic confirm`; vary sound/reboot | Valid digital levels, fault/low/clipped states explicit, stored floor restored; no dB SPL/mm/h claim |
| 8. Secure pair regression | Correct433 boards only; explicitly select secure mode | Authenticated session/ping-pong and existing dashboard validity/rekey observed. Incompatible high-band hardware is not used for this test |
| 9. Direct commissioning gate | Obtain/verify already active profile, units/references/datum/thresholds, permissible cadence/occupancy and HARRIS setup; import only into RAQIB, rebuild/upload manually | Exact active RF/profile match independently recorded; no protected change; no synthetic fixture imported |
| 10. Mode/preview | Select/confirm MARKAZ, inspect link status/preview/OLED | MARKAZ/no auth shown; bounded flat JSON, correct units/boot/seq/ms/age; attempts paced. Runtime age includes RF allowance and can differ from preview |
| 11. MARKAZ reception | Receiver operator observes its existing serial/dashboard logs only | Accepted count advances, error=none, correct physical depth and raw/unit fields; no duplicate/decode fault. RAQIB TX DONE alone is insufficient |
| 12. Stable/empty | Use stable flat reflector or water surface at measured distance; hold empty then nonzero depth | Valid zero distinct from null, depth matches independently measured reference within tolerance agreed before test; stable trend has no ETA |
| 13. Controlled rise | Raise a reflector towards fixed sensor or increase tank water with electronics dry; log measured levels over >=required history and >=six spaced samples | Correct depth direction and one conversion; slope/ETA agree with logged reference and agreed error; no invented ETA during warmup/unstable trend |
| 14. Thresholds | Safely cross the existing installed warning/high/urgent/overflow thresholds; do not edit MARKAZ thresholds | Expected warning escalation; overflow immediate ETA0. If physical bench cannot reach the real thresholds safely, mark threshold test blocked, not passed |
| 15. Water fault | Power down, disconnect echo path safely, repower in isolated rig; also no reflector/out-of-range; restore safely | No echo/out-of-range/unreliable local status, JSON null, MARKAZ water unavailable and elevated warning held; never fault→valid0. Fresh valid history needed after recovery |
| 16. Analog/audio fault | Safely unplug/reconnect and exercise known low/high rail, ADC/I2S errors; retain raw diagnostics | Detected quality faults map to null independently. Floating plausible inputs may evade detection: record undetected disconnect as a limitation, not proof of continuity or a universal test pass |
| 17. Loss/reboot | `link off` to stop telemetry; wait receiver stale limit; restart only under approved occupancy constraints and explicitly confirm if selection was cleared | MARKAZ stale indication/held warning, no safety inferred from silence; new source epoch resets trend, recovery needs sustained data |
| 18. Falling/recovery | Lower the water/reflector depth gradually, then hold below recovery boundaries | Negative slope/no negative ETA; warning clears only after configured hysteresis/history/recovery evidence |
| 19. Radio/timing | Observe scope/logic analyzer on TRIG/Echo/DIO1/SPI plus serial PERF/SCHED while TX, timeouts and NVS operations occur | Record actual trigger gaps, TX start/airtime/completion/abort, stale ages, missed slots and errors. Validate <=60 ms retained audio queue and20 ms setup margin assumptions or fail timing sign-off |
| 20. HARRIS | Existing receiver operator observes hello/status/ACK and actual endpoint, while RAQIB rises/faults/recovers | Correct status/voice ID/TTL/held flags; authentic receipt identified separately from display/playback; no actuation. Reference link firmware may only show USB status and false display/play flags |
| 21. Coexistence | Isolated controlled loss/collision/half-duplex tests with existing HARRIS traffic and agreed node count | Measured delivery/latency/loss/occupancy meets developer-approved criteria; no retry flood or starvation. A successful single packet is not a range/guarantee test |
| 22. Close | `link off`, save sanitized logs/instrument traces and signed test worksheet; rerun file/directory integrity check | No unintended persistent RF; all3134 protected files/653 directories unchanged; every item marked PASS/FAIL/BLOCKED/NOT RUN with evidence |

Numerical sensor accuracy, acceptable missing-slot/loop gap, warning delay, recovery latency and RF-loss tolerances must be agreed before measurements; they are not fabricated from software tests. Direct LoRa has no delivery ACK: turning the receiver off does not itself cause a local TX error. Never unplug the antenna to provoke a fault. Internal DIO1/BUSY/timeout fault injection requires a safe approved test fixture; otherwise mark that portion NOT RUN. Do not mark a blocked/unsupported physical test as passed. Do not invoke protected configure/flash/test scripts to inject USB telemetry. Full display/voice/barrier behavior needs the actual separately owned HARRIS implementation and owner supervision.
""")
    write("INTEGRATION_READINESS.md","""
# Integration readiness decision

**GO for supervised preparation and offline replay. NO-GO for unqualified live integration or field deployment.** Phase6 offline work is complete; physical integration remains unproven.

| Gate | State | Evidence / requirement |
|---|---|---|
| Protected source/config/dependencies | PASS |3134 original SHA-256 files and653 directory paths match baseline/ZIP; no additions/deletions |
| Phase1–5 software regression | PASS | All existing suites rerun successfully, secure invariants and default locked-mode commands included |
| Parser compatibility | PASS, synthetic profiles | Actual unchanged parser accepts generated numbers/nulls and rejects malformed/out-of-range/missing fields |
| Prediction and warning policy | PASS, synthetic scenarios | Actual Engine normalization,2/8 cm/min rise,17/2 min ETA, overflow, stale holding, replay/reboot and recovery assertions |
| Alert construction/scheduling | PASS, host adapters | Exact sendHaris and actual signed-frame codec; real CNG HMAC backend known-answer checked; no RF transport |
| Production firmware compilation | PASS | Sender479596/29512, receiver411016/26384 program/static RAM bytes; pinned toolchain; one existing warning |
| Active deployment profile | BLOCKED | No confirmed live profile; receiver example/fallback disabled and units unknown |
| Unit/datum/policy/acoustic agreement | BLOCKED | Developer must confirm references/thresholds,500 ms versus suggested1 s audio, actual cadence/occupancy and node count |
| Electrical/calibration/sensor accuracy | NOT RUN | Bench wiring, voltage/scope, independent references, real failures and reboot/power tests required |
| Radio completion/timeout/recovery | NOT RUN | Actual DIO1/BUSY/driver behavior, scheduling delays and RF occupancy need measurement |
| MARKAZ/HARRIS RF warning path | NOT RUN | Already enabled paired nodes, receipt/TTL/status and actual output observation; no delivery guarantee |
| Field/security acceptance | NOT APPROVED | Plain JSON unauthenticated, prototype sensors and physical warning/controller validation outstanding |

## Required handoff for the supervised test

Return the sanitized answers in MARKAZ_DEVELOPER_QUESTIONS.md, including an authoritative already-active profile and policy/physical hardware evidence. Supply the actual RAQIB board(s), appropriate RF antenna/load and isolated channel, correctly powered sensors/divider, measured calibration targets, scope/logic analyzer/voltage meter as available, and the operators who own the already configured MARKAZ/HARRIS. Set accuracy/timing/loss acceptance limits and log formats before beginning.

Follow FLASHING_AND_CONFIGURATION and BENCH_TEST_PROCEDURE manually; do not use synthetic compile fixtures or assume a flash clears old mode/calibration. If the receiver is not already enabled elsewhere, or the requested integration needs multi-source reception/units/thresholds/radio settings absent from the unchanged implementation, record the blocker. Only RAQIB may change.

No physical flashing, RF transmission, activation of a deployment profile, network service startup or protected build/config regeneration occurred in Phase6. No physical integration success or emergency delivery guarantee is claimed.
""")
    (HERE/"build-manifest.json").write_text(json.dumps(dict(builds=builds,subprocesses=len(results),
        esp32_core="3.3.12",radiolib="8.0.0",target="esp32:esp32:heltec_wifi_lora_32_V3",
        production_source_modified=False,physical_validation=False,active_profile=False),indent=2))
    print("Wrote eight Phase6 readiness reports and build manifest.")
if __name__=="__main__":main()
