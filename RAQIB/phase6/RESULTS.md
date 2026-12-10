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
