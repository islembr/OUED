# RAQIB Phase 4 results

RAQIB now independently schedules rain, soil, ultrasonic service and OLED refresh, and builds a central sensor snapshot with per-source timing, validity, calibration and diagnostic state. The existing ADC and I²S workers remain the only acquisition tasks. Main-task ultrasonic servicing runs during radio receive polling and inter-ping pacing. The latest measurement timestamps survive retransmission without being restamped.

## Implementation

The final configuration is ultrasonic 100 ms, rain 100 ms, soil 250 ms, microphone 500 ms observation windows, OLED 500 ms and performance diagnostics every five seconds. Freshness limits are 1,000 ms for water, 1,500 ms for rain/soil and 1,000 ms for sound. They are centralized in `acquisition_state.h`. The existing filter and quality algorithms remain, with per-module history cleared on faults and calibration as before. The soil interval gives a five-sample startup window of about one second. Rain and soil schedules are independent within the existing 10 ms worker wakeup. These settings are engineering targets pending physical timing validation.

The central snapshot owns a complete copy of each sensor's measurement, source stamp and age. It also includes source calibration, raw/filtered/normalized quantities and a creation stamp. A random per-boot ID and monotonically incremented internal sequence are ready for the later adapter. Sequence wrap renews the identity. None of this metadata is added to the existing binary frame. The packet encoder still writes the same offsets and invalid sentinels. Water globals used by the encoder are synchronized from the complete central snapshot. ADC conversions spanning a calibration change are discarded by generation comparison.

`show()` queues text for a 500 ms I²C refresh. UART input handles at most 64 bytes and one complete command per main-task service, and button debounce uses elapsed time. Performance messages are formatted at most once every five seconds and drained in available chunks of up to 64 bytes. Existing command-response and link logs still have their earlier potential to block when the console cannot keep up.

See [architecture](ARCHITECTURE.md), [timing analysis](TIMING_ANALYSIS.md), and [hardware checks](HARDWARE_TEST_CHECKLIST.md).

## Tests

The Phase 4 native test exercises independent schedules, interval changes, uint32 rollover, delayed acquisition with skipped slots, simulated radio stalls, continued worker schedules, snapshot value consistency, per-source age and stale transitions, reboot initialization, calibration/filter reset and fresh recovery. These simulations exercise the portable production scheduling and snapshot code. They are not physical timing measurements.

All previous Phase 1–3 automated tests were rerun. The Phase 1 native water and actual calibration-function harnesses passed, along with eight Python checks for crypto/radio hashes, GPIOs, packet offsets and validity, and original workspace hashes. The Phase 2 native analog and three Python dashboard tests passed. The Phase 3 native acoustic and two Python dashboard tests passed. All three embedded JavaScript dashboard tests passed. The Phase 3 portable processing tests still evaluate both 250 and 500 ms windows.

From the RAQIB directory, compile `phase4/tests/scheduling_test.cpp` with a native C++11 compiler and include directory `01_NodeB_Sender/NodeB_Sender`, then execute it. The prior reports contain their regression commands. The native build used `-Wall -Wextra -Werror`. Firmware builds use the retained pinned Phase 3 environment, with Arduino ESP32 3.3.12, RadioLib 8.0.0, SSD1306 2.5.18, GFX 2.0.0 and BusIO 1.17.4. No dependency reinstall or deletion was required.

## Compilation and resource consumption

Both final sketches compiled and linked with exit code **0** for `esp32:esp32:heltec_wifi_lora_32_V3`. Application image headers identified ESP32-S3 chip ID `9`. The receiver source remains byte-identical to Phase 3. The matched receiver and existing dashboard retain the earlier validity semantics.

| Target | Phase 3 program bytes | Phase 4 program bytes | Delta | Phase 3 static RAM | Phase 4 static RAM | Delta |
|---|---:|---:|---:|---:|---:|---:|
| Sender | 464,856 | 470,160 | +5,304 | 27,096 | 28,928 | +1,832 |
| Receiver | 411,016 | 411,016 | 0 | 26,384 | 26,384 | 0 |

Both builds used `--warnings all`. The receiver had zero warnings. The sender retains the previously documented unused protected `getI32LE` helper. An intermediate build exposed an unused periodic analog reporter after central diagnostics replaced it, and that unused function was removed before the final build. Runtime task stacks and DMA use are additional to the static RAM report. The ADC and acoustic task counts and configured stack sizes remain unchanged.

The final sender application image is 470,304 bytes with SHA-256 `2aa017613f38e28a1ea228fb50297280188a6feeecf3be86a852240b18142eb6`. The receiver image is 411,168 bytes with SHA-256 `aef420d07ab6f82de3cc4ff2fdceae173ca2c79825247522045006a2dc7b4f07`. Image size and program storage accounting differ by image padding and headers. The compiled header copies matched the final source after generated line directives were removed. Source and image hashes are recorded in [build_manifest.json](build_manifest.json). The retained `phase4/.build` contains the final build outputs and logs. No deletion was attempted.

## Modified files

| File relative to RAQIB | Change |
|---|---|
| `01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino` | Cooperative ultrasonic and serial service, central snapshot consumer, radio pacing, OLED queue, performance counters and internal source identity. |
| `01_NodeB_Sender/NodeB_Sender/analog_runtime.h` | Independent schedules and timing stamps, consistent calibration/measurement snapshots, calibration generations. |
| `01_NodeB_Sender/NodeB_Sender/acoustic_runtime.h` | 500 ms default and a snapshot containing calibration metadata and fault counters. |
| `01_NodeB_Sender/NodeB_Sender/acquisition_state.h` | Portable scheduler, timing statistics, snapshot and per-source freshness. |
| `phase4/tests/scheduling_test.cpp` | Simulated scheduling, stalls, calibration, freshness and snapshot tests. |
| `phase4/entry_hashes.json` | Entry hashes for source review, without copied key contents. |
| `phase4/build_manifest.json` | Final source and application image digests. |
| `phase4/RESULTS.md`, `phase4/ARCHITECTURE.md`, `phase4/TIMING_ANALYSIS.md`, `phase4/HARDWARE_TEST_CHECKLIST.md` | Audit, design, timing evidence and remaining validation. |

## Remaining limits and Phase 5 readiness

The sensor model is ready to supply a future RAQIB adapter with raw or normalized values, source age, calibration state and explicit unavailable values. MARKAZ/HARRIS integration is still subject to the existing compatible RF band, live profile, units, datum, freshness and security constraints in the Phase 1 audit. The new internal metadata is not transmitted in this phase.

The future publisher must also choose a representative sample timestamp for a multi-sensor packet, carry true age to the receiver, and start a new source epoch when the mounting datum or transmitted units change. The central snapshot exposes the current mounting height and calibrations for that decision. The present internal boot identifier changes at boot and sequence rollover, and has no MARKAZ protocol effect yet.

A synchronous radio call, Preferences operation or legacy serial log can still interrupt main-owned ultrasonic service. The 30 ms echo wait and OLED transfer also delay main polling. The exact deadline, jitter, free heap and interference with DMA need measurement on the board. Acquisition service inside polling preserves protocol behaviour but can change RTT and wall-clock packet timing. The proposed Phase 5 follow-up, if measurements justify it, is interrupt-based echo capture or a bounded worker for ultrasonic acquisition on RAQIB. The current phase establishes no guaranteed flood-warning deadline.

Physical ADC timing, I²S alignment, acoustic/analog accuracy, flash retention, RF delivery and watchdog behaviour remain pending. Firmware was not flashed. The existing Phase 3 `.build` directory was reused in place, with no recursive cleanup or changes to protected reference files.

## Protected reference verification

Before edits and after validation, all **3,134 protected paths** matched the original SHA-256 baseline and ZIP, with zero added, missing or modified files. The canonical inventory hash remains `a08331e47d61a57393c8eabe261b42c67152c909041e2ddb162bf8eab7d84eeb`. The water, analog and acoustic portable algorithms and receiver source also match their Phase 4 entry hashes. No credentials or cryptographic keys are copied into reports.
