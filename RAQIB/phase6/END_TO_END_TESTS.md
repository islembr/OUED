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
