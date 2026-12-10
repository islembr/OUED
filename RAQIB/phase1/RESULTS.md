# RAQIB Phase 1 validation and closure

Phase 1 adds explicit mounting-height calibration, reliable echo acquisition
and fail-closed depth reporting to the existing RAQIB binary pair. Closure
validation covers the sender, receiver and dashboard, plus a separate
[compatibility audit](MARKAZ_COMPATIBILITY.md). Physical validation and RF
measurements remain open. The MARKAZ and HARRIS reference tree is read-only.

## Automated validation

**Passed** with installed MinGW GCC 5.1.0, C++11, `-Wall -Wextra -Werror`:

- Portable acquisition test executable: first boot uncalibrated; valid/invalid
  calibration values; empty terrain and below-datum clamping; stable water;
  median with jitter; gradual rise; sustained rapid rise; abrupt sustained
  step; isolated erroneous echo; disconnect/no echo; both range boundaries and
  range failures; reconnection requiring three fresh samples; stale history;
  disable/re-enable; 65 ms trigger guard and millis rollover; serialized record
  restoration and corrupt/legacy record rejection; narrowed installation range.
- Actual sender calibration functions with a simulated Preferences store:
  proposal/confirmation, malformed values, rejected `b`, no-proposal confirmation,
  write/readback, recreated acquisition object and restored height, unconfirmed
  proposal lost at reboot, expiry, cancelled proposal, storage failure, corrupt
  records and mode toggling. This simulates reboot/NVS; it does not test flash
  hardware, power-loss atomicity or the complete serial/button hardware path.
- Eight Python unittest cases passed: unchanged crypto/radio hashes; sender
  GPIO assignments; binary field offsets/sizes; all out-of-scope baseline file
  hashes; invalid depth becomes null; valid zero/positive depth; missing/invalid
  payload handling; stale telemetry invalidation.
- Actual embedded JavaScript executed under Node with a minimal DOM/API stub:
  all seven status labels, valid zero, fault depth suppression, raw diagnostics
  and stale data passed. This is not a browser screenshot or physical OLED test.
- A temporary native packet probe ran the actual sender field expressions and
  receiver extraction and validity gate from both sketches. It passed for all
  five invalid state codes, valid zero, positive depth, and inconsistent
  status/validity/depth combinations. The probe exercises the plaintext
  measurement fields. It does not emulate the radio or run the ESP32 crypto.

Commands from workspace root:

```powershell
& 'C:\Users\LENOVO\AppData\Local\Programs\Python\Python313\python.exe' ESP32_LoRa_Project\ESP32_LoRa_Project\phase1\tests\run_tests.py --cxx C:\Users\LENOVO\.platformio\packages\toolchain-gccmingw32\bin\g++.exe
& 'C:\Users\LENOVO\.cache\codex-runtimes\codex-primary-runtime\dependencies\node\bin\node.exe' ESP32_LoRa_Project\ESP32_LoRa_Project\phase1\tests\dashboard_test.js
```

The native compiler initially failed under the sandbox; the successful run
used normal host execution and its DLL directory on the child-process PATH.
The runner configures that PATH automatically.

## Binary water measurement verification

The current encrypted ping remains 81 bytes (9-byte header, 56-byte plaintext
after encryption, 16-byte authentication tag). The encrypted pong remains
33 bytes. The offsets below are measured from the plaintext start. Encoding
is little endian. [Sender source](../01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino)
· [Receiver source](../02_NodeA_Receiver/NodeA_Receiver.ino)

| Field | Offset | Invalid depth | Valid zero depth |
|---|---:|---|---|
| Status | 28 | `0` disabled, `1` no echo, `4` uncalibrated, `5` out of range, or `6` unreliable | `2` valid empty |
| Validity | 29 | `00` | `01` |
| Raw distance ×10 | 30–33 | Raw when an echo exists, else signed `-1` | Raw diagnostic distance |
| Water depth ×10 | 34–37 | Signed `-1`, bytes `FF FF FF FF` | Signed `0`, bytes `00 00 00 00` |
| Echo duration, µs | 38–41 | `0` on no echo or disabled, raw duration when available | Measured duration |

The sender encodes the invalid sentinel regardless of the numeric value in the
working depth variable when validity is false. The receiver reads signed
depth and gates it on an authenticated ping, validity exactly `1`, status `2`
or `3`, and nonnegative depth. Its OLED displays `-- cm` for faults. Receiver
serial reports a signed `-0.1` cm sentinel after scaling. The Python dashboard
uses the validity and status, maps invalid or stale depth to JSON `null`, and
displays a dash. A real empty measurement survives as numeric zero. These
results apply to the updated sender/receiver/dashboard path and consumers that
honour the wire validity. Interpreting the raw distance field or discarding
validity at an external consumer would violate the contract.

## Firmware compilation

The prior `RadioLib.h` dependency failure was resolved by installing
RadioLib **8.0.0**, the release matching the existing `ConfigLoRa_t`,
`radio.begin(config)` and `RadioLibTCXOVoltage_t` API. MARKAZ’s own RadioLib
7.1.2 is part of its read-only reference environment. The isolated RAQIB
environment uses Arduino CLI **1.4.1** and Espressif Arduino core **3.3.12**.
The board query returned **Heltec WiFi LoRa 32(V3)**, FQBN
`esp32:esp32:heltec_wifi_lora_32_V3`, MCU `esp32s3` and the matching board
variant. [RadioLib release](https://github.com/jgromes/RadioLib/releases/tag/8.0.0)
· [Espressif core release](https://github.com/espressif/arduino-esp32/releases/tag/3.3.12)

**Both pinned firmware builds compiled and linked successfully.**

| Target | Exit code | Program storage, of 3,342,336 B | Static RAM, of 327,680 B |
|---|---:|---:|---:|
| Node B sender | 0 | 469,944 B | 27,984 B |
| Node A receiver | 0 | 410,012 B | 26,384 B |

The sender reported an unused `getI32LE` helper. The receiver reported an
unused `dcm` variable in its OLED page. Both were compiler warnings and remain
in the firmware source. The build used the existing features and protocol.
Both application image headers reported ESP32-S3 chip ID `9`. The generated
application image SHA-256 digests were:

- Sender, 470,096 B, `c8afbdc6945ab9039faa73909e36d3140dda9565c2d730b3901541afaf3e69ca`.
- Receiver, 410,160 B, `33fc13e60e0d0fc06345a46b2802d2de3e571192d683cc92a26edaac5f2137f0`.

| Dependency | Version or origin |
|---|---|
| RadioLib | 8.0.0, Arduino library index archive |
| Adafruit SSD1306 | 2.5.18, Arduino library index archive |
| Adafruit GFX Library | 2.0.0, Arduino library index archive |
| Adafruit BusIO | 1.17.4, GFX dependency, Arduino library index archive |
| SPI, Wire, Preferences, ESP_I2S | Bundled with Espressif Arduino core 3.3.12 |
| mbedTLS and ESP32-S3 SDK | Bundled with the 3.3.12 ESP32-S3 libraries |

All four library ZIPs matched the SHA-256 checksums in the Arduino library
index. The sketches used the existing firmware source, with full compiler
warnings enabled for the pinned build. Arduino CLI requires a sketch folder
that matches the sketch filename. The receiver was compiled from an identical
staged copy in a folder named `NodeA_Receiver`. The source in
`02_NodeA_Receiver` kept its existing path.

To reproduce with the same pins and an Arduino CLI configuration that points
to isolated `data`, `downloads` and `user` directories, set `$raqibConfig` to
that YAML file and run these PowerShell commands from the RAQIB bundle. Set
`board_manager.additional_urls` in the YAML to include the [Espressif package
index](https://espressif.github.io/arduino-esp32/package_esp32_index.json).

```powershell
arduino-cli --config-file $raqibConfig core update-index
arduino-cli --config-file $raqibConfig core install esp32:esp32@3.3.12
arduino-cli --config-file $raqibConfig lib update-index
arduino-cli --config-file $raqibConfig lib install --no-deps 'RadioLib@8.0.0' 'Adafruit SSD1306@2.5.18' 'Adafruit GFX Library@2.0.0' 'Adafruit BusIO@1.17.4'
arduino-cli --config-file $raqibConfig compile --warnings all --fqbn esp32:esp32:heltec_wifi_lora_32_V3 .\01_NodeB_Sender\NodeB_Sender
New-Item -ItemType Directory -Force .\phase1\scratch\NodeA_Receiver | Out-Null
Copy-Item -LiteralPath .\02_NodeA_Receiver\NodeA_Receiver.ino -Destination .\phase1\scratch\NodeA_Receiver\NodeA_Receiver.ino
arduino-cli --config-file $raqibConfig compile --warnings all --fqbn esp32:esp32:heltec_wifi_lora_32_V3 .\phase1\scratch\NodeA_Receiver
```

The preliminary sender compile with the locally installed 3.3.3 core and the
same external libraries also completed (516,259 bytes of program storage and
26,576 bytes of static RAM). It served as an independent dependency check while
the pinned core installed.

## Phase 1 implementation reviewed

The original sender, receiver, dashboard and guide were read from the RAQIB
archive and matched the pre-edit hashes. The reviewed differences covered
calibration state and commands, range/median/freshness logic, wire validity,
OLED messages, and Python normalization. The original handshake wrappers
matched line for line. Existing regression checks matched the protected crypto
and radio sections and the sender GPIO assignments and wire offsets. The
portable C++ harness exercises the actual calibration functions with mock
Preferences. ESP32 flash persistence, the push button, and serial buffering
remain bench checks.

## Phase 1 implementation files

All paths below are relative to `ESP32_LoRa_Project/ESP32_LoRa_Project`.

| File | Change |
|---|---|
| `01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino` | Operator calibration, Preferences persistence, line commands, acquisition integration, invalid depth/raw diagnostics and OLED faults |
| `01_NodeB_Sender/NodeB_Sender/water_level.h` (new) | Portable calibration record, measurement validation, median/trend reliability, freshness and trigger guard |
| `02_NodeA_Receiver/NodeA_Receiver.ino` | Fault/status decoding, fail-closed validity and correct OLED labels |
| `03_PC_Dashboard/dashboard.py` | Invalid/stale depth null handling, raw distance diagnostics and status labels |
| `GUIDE.txt` | Replaced automatic baseline instructions; commissioning and sender path corrected |
| `phase1/BASELINE.md` (new) | Workspace identification and original behaviour/protocol |
| `phase1/baseline_hashes.json` (new) | Pre-edit workspace file hashes, no copied key contents |
| `phase1/invariants.json` (new) | Pre-edit protected crypto/radio hashes and radio constants |
| `phase1/CALIBRATION.md` (new) | Operator procedure, migration, measurement semantics and build/test instructions |
| `phase1/tests/water_level_test.cpp` (new) | Portable acquisition scenarios |
| `phase1/tests/calibration_harness.cpp` (new) | Actual sender function simulation with Preferences stand-in |
| `phase1/tests/run_tests.py` (new) | Native runner, dashboard data tests, compatibility and scope checks |
| `phase1/tests/dashboard_test.js` (new) | Actual dashboard JavaScript display checks |
| `phase1/RESULTS.md` (new) | This results/change/hardware validation report |

Original archives, older sketches, private key file, original SHA256SUMS.txt
and every MARKAZ/HARRIS project file retain their baseline hashes. The original
SHA256SUMS.txt represents the supplied package, not the updated files.

## Closure changes and reference integrity

The closure updated this report and the [MARKAZ compatibility audit](MARKAZ_COMPATIBILITY.md)
inside RAQIB. The sender, acquisition header, receiver and dashboard matched
their SHA-256 hashes at the start of this review. Phase 2 implementation and
the Phase 1 communication protocol were outside the closure scope.

The review verified all **3,134 files** in the extracted `sentine-master` tree
against both the pre-Phase 1 [baseline](baseline_hashes.json) and the original
ZIP entries. The path sets and individual SHA-256 digests matched before and
after the audit: **0 changed, 0 added, 0 missing**. The check includes the
packaged HARRIS interface and test implementation. The inventory SHA-256 is
`a08331e47d61a57393c8eabe261b42c67152c909041e2ddb162bf8eab7d84eeb`, using
sorted workspace-relative paths with `/` separators and UTF-8 digest, two
spaces, path, LF per entry. The original `sentine-master.zip` SHA-256 is
`efe09dac737730df75b303aa274a6029ae33af6b783ef9032acabf5ff1d37bf8`.

## Remaining hardware validation

After restoring the compatible build dependencies, compile and flash the
matched sender/receiver pair and run these bench/installation checks:

| Scenario | Required observation |
|---|---|
| First boot with no confirmed record / legacy record only | Uncalibrated, valid=0, depth sentinel; no echo can create calibration |
| Manual calibration | Independently measured datum accepted only after mount/confirm; invalid inputs rejected |
| Reboot / power cycle | Confirmed height restored; three fresh samples required; interrupted flash writes fail closed or retain the previous confirmed record |
| Empty terrain | Valid zero depth, not a fault |
| Stable water | Median depth agrees with independent measurement within a site-defined tolerance |
| Gradual rise | Valid tracking with the expected median lag |
| Rapid rise / step | Sustained new level accepted; measure actual detection latency under radio retries/rekeying |
| Isolated erroneous echo | No false large valid depth; measure recovery time |
| Probe disconnected | No echo, valid=0; stale history discarded |
| Probe outside near/far limits | Out of range, valid=0; retain raw diagnostics when echo exists |
| Probe reconnected | Three fresh reliable samples before valid depth returns |
| Acquisition disabled | Explicit disabled state; never a valid zero |
| Receiver/USB disconnected | Dashboard current depth suppressed after link loss/staleness |

Verify GPIO4 trigger pulse width, the 65 ms trigger guard (physical spacing
above the module's 60 ms recommendation), GPIO5 ECHO
divider voltage, real mounting datum, surface reflectivity, temperature effects,
foam/spray/turbulence, sensor supply stability and the usable outdoor range.
Check OLED fault text on both boards and replay/handshake/rekey recovery with
the unchanged secure link. Validate the maximum tolerable response latency and
filter thresholds against the actual site; simulation does not establish flood
warning performance. No MARKAZ integration, HARRIS work, environmental redesign
or deployment radio change is included in this phase.
