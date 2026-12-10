# Phase 5 — offline implementation and validation

Date: 2026-12-10. Scope: RAQIB only. MARKAZ/HARRIS were read-only. No board was flashed, no live RF packet was sent, and no physical validation is claimed. Phase 6 was not started.

## Outcome and deployment blocker

Two explicitly confirmed, persisted modes are implemented: original secure standalone and direct MARKAZ JSON. The production image starts with TX locked unless it restores a valid confirmed selection. Acquisition, calibration, coherent snapshots and diagnostics continue while locked. There is no automatic downgrade.

The supplied authoritative reference is **not a live deployment profile**: `config/example.json` has `radio_confirmed=false`, `frequency_mhz=null`, and all sensor units `unknown`. The fallback firmware header has `RADIO_ENABLED=false`; its 868 MHz example does not establish an active radio channel. No active `config/local.json` or `firmware/include/local_config.h` was found. RAQIB cannot make that disabled MARKAZ receive without changing the protected receiver. This remains a blocker under the permanent constraint. An operator may supply evidence of an already configured, enabled external MARKAZ deployment; RAQIB can then import its supported profile without writing any reference file. No arbitrary live frequency or units were selected here.

## Changes

Existing files changed:

- `01_NodeB_Sender/NodeB_Sender/analog_sensor.h`
- `01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino`
- `01_NodeB_Sender/NodeB_Sender/water_level.h`

New production headers: `markaz_telemetry.h` (portable profile validation, bounded JSON, identity, mode records, airtime gate), `markaz_profile.h` (deliberately locked deployment placeholder), and `link_runtime.h` (serial confirmation, Preferences persistence and diagnostics), all beside the sender sketch.

The sender routes coherent snapshots to the selected mode, cancels pending secure handshake work on a confirmed switch, configures the MARKAZ SX1262 separately and uses asynchronous `startTransmit`/`finishTransmit`. The original secure crypto region, binary offsets, RF defines and `initRadio` are unchanged by regression hashes. There is no new ACK or retry protocol. Water/ADC readings gain internal filter-history ages based on actual retained sample timestamps, including irregular schedules and uint32 wrap; acquisition/filter behavior and wire layout remain unchanged. The unchanged receiver and dashboards still serve secure mode; direct MARKAZ diagnostics use serial/OLED and JSON preview.

All eight requested Markdown reports, profile generator, compile-fixture staging script, validation runner, report generator, tests/stubs, build/test logs, integrity evidence and manifests are inside `phase5`. The complete file/hash inventory is in `file-manifest.json`; firmware image SHA-256 values and ESP32-S3 chip IDs are included. Retained `.build` directories include firmware and native artifacts. The active-profile fixture is marked **COMPILE ONLY — DO NOT FLASH**, and does not overwrite the production profile.

## Builds and regression

Target: `esp32:esp32:heltec_wifi_lora_32_V3`, ESP32-S3. Arduino ESP32 3.3.12; RadioLib 8.0.0; SSD1306 2.5.18; GFX 2.0.0; BusIO 1.17.4. Retained Phase 3 toolchain was used without changing reference dependencies. All three builds compiled and linked successfully.

| Build | Program bytes | Static RAM bytes | Result |
|---|---:|---:|---|
| Production sender, locked profile | 479,596 | 29,512 | PASS |
| Sender, synthetic active MARKAZ profile | 479,656 | 29,512 | PASS |
| Unchanged Node A receiver | 411,016 | 26,384 | PASS |

Phase 4 sender baseline: 470,160 / 28,928 bytes. Production sender delta: +9,436 program bytes and +584 static RAM bytes. Receiver remains 411,016 / 26,384 bytes. Runtime heap, task stack high-water marks, real SPI/flash latency and radio timing require hardware measurements; static RAM is not total runtime usage.

The existing unused sender `getI32LE` warning remains in the preserved crypto region; it was not removed or suppressed. The receiver build has no sketch warnings. Initial native/ESP32 execution hit Windows sandbox DLL relocation failures; approved unrestricted compiler runs succeeded. An initial string-literal compilation error and Windows host printf-mode issue were corrected before final validation. Logs reflect final results.

All Phase 1–4 native, Python and embedded dashboard JavaScript checks passed. New tests exercise the actual unchanged MARKAZ parser/engine/replay guard, serializer, timing, persisted mode records and actual serial mode commands with simulated Preferences. Seventeen subprocess invocations succeeded (native compile/run pairs, Python suites, JavaScript suites); Python totals: 8 Phase 1, 3 Phase 2, 2 Phase 3, 4 profile tests, with multiple subcases. See [test evidence](COMPATIBILITY_TESTS.md), `validation.log` and `test-results.json`.

## Integrity and readiness

All **3,134** protected paths and SHA-256 values matched the original Phase 1 baseline and original ZIP, before Phase 5 implementation, before final tests and after final tests. Added, deleted and modified counts: **0 / 0 / 0**. `integrity.json` retains machine-readable comparisons, and `entry_hashes.json` records the RAQIB entry baseline. Original inventory hash recorded by prior audits: `a08331e47d61a57393c8eabe261b42c67152c909041e2ddb162bf8eab7d84eeb`. This is not a replacement for per-file comparison.

Software implementation and offline validation are complete. Live integration is blocked by the absent active profile and pending hardware/RF commissioning. Plain JSON has no application authentication or encryption. Half-duplex collisions and warning delivery remain unverified. Phase 6 must not be treated as deployment-ready solely from these results. See [hardware checklist](HARDWARE_TEST_CHECKLIST.md) and [configuration guide](CONFIGURATION_GUIDE.md).
