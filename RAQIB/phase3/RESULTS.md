# RAQIB Phase 3 results

The sender continuously acquires INMP441 audio with a separate, bounded I²S worker. The 250 ms default uses a 4,000-sample DC-corrected RMS and peak calculation and an optional 500 ms build setting. Acquisition errors, incomplete data, overruns, stale readings, clipping and persistent nonzero constants are distinguished locally. The receiver and dashboard hide unavailable values and still display valid quiet levels. Operators can confirm or clear a separate relative background reference through the sender console.

See [signal processing and memory](SIGNAL_PROCESSING.md), [calibration](CALIBRATION.md), and the [physical test checklist](HARDWARE_TEST_CHECKLIST.md).

## RAQIB compatibility

The original 56-byte payload still uses the signed dBFS tenths field at offsets 52–53 and the unsigned peak percentage at 54–55. A valid pair is −1200 through 0 and 0 through 100. An unavailable pair uses the existing fields with values outside those domains, `INT16_MIN` and `UINT16_MAX`. The matched receiver gates on both ranges. Receiver USB status adds `mic_valid` and the dashboard API returns null for unavailable or stale readings. A legacy receiver can display the out-of-domain values numerically. A legacy sender's former −99 dBFS placeholder is within the valid range, so the updated receiver cannot identify that legacy fault. Use the matched sender and receiver. Fault reasons, raw extrema and calibration provenance remain in the sender's diagnostics. The encrypted frame format, offsets, length, crypto and radio settings passed the existing invariants.

## Read-only MARKAZ audit

The existing MARKAZ JSON parser requires `rain_sound` even when its value is missing. JSON `null` represents an unavailable reading and becomes internal NaN. An omitted key, a wrong type, or a number outside the configured range rejects the message. The default `unknown` profile accepts finite values with absolute magnitude at most 1,000,000 but does not compute a sound index. The `dbfs` profile accepts −120 to 0 directly. The `index` profile and the built-in demonstration configuration expect 0–100. They would need a separately agreed RAQIB-side mapping, or null when unavailable. The MARKAZ engine also requires finite and ordered quiet and strong references to compute its relative activity index, in the applicable input units. A relative dB value above a RAQIB noise floor is a different quantity from either absolute dBFS or the MARKAZ index. [Parser](../../../sentine-master/sentine-master/firmware/include/input.h) · [Unit configuration](../../../sentine-master/sentine-master/configure.py) · [MARKAZ engine](../../../sentine-master/sentine-master/firmware/include/engine.h) · [Phase 1 compatibility audit](../phase1/MARKAZ_COMPATIBILITY.md)

A future adapter can use absolute RAQIB dBFS directly when the deployed profile expects dBFS. It should translate invalid data to null, with a deployment decision on whether a digital-zero window is useful. No transport adaptation is present in Phase 3.

## Automated verification

- Phase 3 native C++ passed signed decoding and padding, silence, 250 and 500 ms synthetic sine windows, known RMS and peak, DC rejection, one-count amplitude at high DC, signed limits, clipping, abnormal constant samples, stale and incomplete data, simulated driver failures and overruns, recovery, calibration restrictions and simulated Preferences persistence.
- Phase 3 Python and dashboard JavaScript tests passed valid low values and zero peak, invalid field pairs, and stale telemetry handling.
- Phase 2 C++ and three Python checks passed. Phase 1 and Phase 2 dashboard JavaScript tests passed.
- Phase 1 water and calibration executables and all eight Python checks passed, including RF, crypto, packet, GPIO and workspace invariants. The pin test now inspects the equivalent assignments in the dedicated I²S runtime.

Portable tests can be run from the RAQIB directory with a native compiler, Python and Node:

```text
g++ -std=c++11 -Wall -Wextra -Werror -I 01_NodeB_Sender/NodeB_Sender phase3/tests/acoustic_test.cpp -o acoustic_test
./acoustic_test
python phase3/tests/test_dashboard.py
node phase3/tests/dashboard_test.js
python phase1/tests/run_tests.py --cxx <native-g++-path>
node phase1/tests/dashboard_test.js
g++ -std=c++11 -Wall -Wextra -Werror -I 01_NodeB_Sender/NodeB_Sender phase2/tests/analog_sensor_test.cpp -o analog_test
./analog_test
python phase2/tests/test_analog_dashboard.py
node phase2/tests/dashboard_test.js
```

## Firmware compilation

The pinned environment is Arduino CLI 1.4.1, Espressif Arduino ESP32 3.3.12, RadioLib 8.0.0, Adafruit SSD1306 2.5.18, GFX 2.0.0 and BusIO 1.17.4. Target FQBN is `esp32:esp32:heltec_wifi_lora_32_V3`. For this audit a local package index selected only the ESP32-S3 build dependencies after the full install stalled downloading the unused RISC-V toolchain. The official core, Xtensa compiler, ESP32-S3 SDK, build tools and Arduino library archives matched their package-index SHA-256 digests. See the [Phase 1 build commands](../phase1/RESULTS.md#firmware-compilation).

Both sketches compiled and linked with exit code **0**. Both generated image headers identify ESP32-S3 chip ID `9`.

| Target | Program storage of 3,342,336 bytes | Static RAM of 327,680 bytes | Warnings |
|---|---:|---:|---:|
| Sender | 464,856 | 27,096 | 1 |
| Receiver | 411,016 | 26,384 | 0 |

The remaining sender warning is the protected unused `getI32LE` helper, also documented in Phase 2. The sender image is 465,008 bytes with SHA-256 `08d7ecd253da6b46172c7c242921c231234c2dab7f0a7f52367f58108f960453`. The receiver image is 411,168 bytes with SHA-256 `bd65e005bce348f6bf655c53f8e104c21ee3c1eeba67f89ab98d2523d090c006`. The receiver staging copy matched the source, and the acoustic headers matched the compiler's staged copies after accounting for generated line directives. Firmware was not flashed.

The build outputs, logs and isolated dependencies remain in `phase3/.build`. Automatic approval review rejected recursive scratch cleanup as blocked by policy, without a more specific reason. This affects cleanup only. Treat generated firmware and staged source with the same confidentiality as the original key-bearing firmware sources.

## Modified files

| File | Change |
|---|---|
| `01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino` | Hooks worker, serial control and wire snapshots into the sender. |
| `01_NodeB_Sender/NodeB_Sender/acoustic.h` | Portable signed decoding, DSP, quality, and baseline validation and persistence helpers. |
| `01_NodeB_Sender/NodeB_Sender/acoustic_runtime.h` | ESP32 I²S RX task, fault recovery, Preferences and diagnostics. |
| `02_NodeA_Receiver/NodeA_Receiver.ino` | Acoustic field validation, USB status and OLED dBFS display. |
| `03_PC_Dashboard/dashboard.py` | Acoustic validity and stale-field handling, dBFS label. |
| `GUIDE.txt` | Links the Phase 3 acoustic instructions. |
| `phase1/tests/run_tests.py` | Verifies the same I²S pin assignments after the driver change. |
| `phase3/tests/acoustic_test.cpp`, `phase3/tests/test_dashboard.py`, `phase3/tests/dashboard_test.js` | Native acoustic and dashboard regressions. |
| `phase3/RESULTS.md`, `phase3/CALIBRATION.md`, `phase3/SIGNAL_PROCESSING.md`, `phase3/HARDWARE_TEST_CHECKLIST.md` | Implementation, operation and validation evidence. |

## Protected files and field validation

Before and after source changes, all 3,134 protected MARKAZ/HARRIS paths matched the original SHA-256 inventory and original ZIP, with zero additions, removals or differences. The aggregate remained `a08331e47d61a57393c8eabe261b42c67152c909041e2ddb162bf8eab7d84eeb`. Electrical signal quality, physical sample alignment, actual ADC and radio timing, persistent flash behaviour, acoustic accuracy and RF performance still require bench validation.
