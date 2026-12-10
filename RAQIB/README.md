# Oued Sentinel — RAQIB

RAQIB acquires environmental measurements for Oued Sentinel, a distributed flood early-warning prototype. MARKAZ receives telemetry, estimates water trends and warnings, and forwards status to HARRIS. RAQIB owns sensor acquisition and its communication adapter. **MARKAZ and HARRIS are authoritative, read-only references and are not included in this release.**

**Status:** Phases 1–6 passed offline software validation. Firmware builds and tests against the unchanged MARKAZ parser, prediction engine and alert-generation logic passed. **Live RF interoperability, physical sensors, timing, range and HARRIS display/voice execution have not been validated. This is a teammate-review and supervised bench release, not field deployment approval.**

## Hardware and GPIOs

Target: **Heltec WiFi LoRa 32 V3, ESP32-S3 + SX1262**. Verify its physical RF variant and matching antenna: the original secure pair uses 433.920 MHz; supported MARKAZ deployments use a separately verified high-band profile. Software cannot change the board's RF matching network.

| Device | Assignment |
|---|---|
| HC-SR04 | TRIG4, ECHO5 through suitable voltage divider/level shifter |
| MH-RD plate AO | GPIO2 |
| Soil probe AO | GPIO3; verify strapping behavior |
| INMP441 | BCLK6, WS7, DIN41, left slot |
| SX1262 internal SPI | NSS8, SCK9, MOSI10, MISO11, RST12, BUSY13, DIO1=14 |
| OLED | SDA17, SCL18, reset21, power36 active low |
| Button | GPIO0 |

Never connect nominal 5 V Echo/AO directly to ESP32 inputs. Measure the actual module outputs and supply transients. See the [bench wiring and pass/fail procedure](phase6/BENCH_TEST_PROCEDURE.md).

## Software architecture

- `01_NodeB_Sender/NodeB_Sender`: sender sketch, portable water/analog/acoustic acquisition, coherent snapshot/freshness/scheduling, mode selection and bounded MARKAZ serialization.
- `02_NodeA_Receiver`: original secure standalone receiver.
- `03_PC_Dashboard`: Python serial-to-browser dashboard for the secure receiver; this is separate from MARKAZ's dashboard.
- `phase1`–`phase6`: source-level tests, calibration/interface documentation and historical software validation evidence.
- `tools`: private local provisioning and a portable release test runner.

Water is sampled nominally every100 ms, rain100 ms, soil250 ms and audio uses500 ms windows. Independent ADC/I2S workers feed coherent snapshots; latest-source stale limits are1000/1500/1000 ms for water/analog/audio. Median filters track retained sample ages. Invalid measurements retain diagnostics and never silently become valid zero depth/percent.

## Communication modes

**Secure standalone:** matched RAQIB sender/Node A receiver use PSK-authenticated X25519, HKDF-SHA256, HMAC-SHA256, AES-256-GCM and the preserved binary layout/rekey rules. Original RF settings:433.920 MHz, BW500 kHz, SF6, CR4/5, sync0x12, preamble8, +5 dBm. A PSK is required locally on both boards. Physical extraction of firmware/key material remains a limitation.

**MARKAZ integration:** direct <=255-byte flat JSON with four required sensor fields and boot/seq/ms/age metadata, no Node A or secure handshake dependency. Invalid fields map independently to null. Radio settings and units must match an authoritative active receiver profile. TX is asynchronous, conservatively paced, and has no delivery ACK. **This mode has no application-layer authentication or encryption.** HARRIS authentication does not authenticate incoming RAQIB data. See [schema](phase5/TELEMETRY_SCHEMA.md), [radio settings](phase5/RADIO_CONFIGURATION.md) and [security modes](phase5/SECURITY_MODES.md).

### Current deployment blocker

The supplied MARKAZ reference has radio disabled/unconfirmed, no selected frequency and all sensor units unknown; no active local profile was supplied. A synthetic test profile must never substitute for a production profile. MARKAZ mode remains locked. Obtain an already active external receiver profile and agreement on units, datum, thresholds, acoustic window and cadence from the [developer questionnaire](phase6/MARKAZ_DEVELOPER_QUESTIONS.md). Do not modify MARKAZ/HARRIS to resolve this blocker. The suggested one-second MARKAZ audio contract versus RAQIB's500 ms window also needs explicit agreement.

## Dependencies and build

Validated firmware dependencies: Arduino ESP32 core **3.3.12**, RadioLib **8.0.0**, Adafruit SSD1306 **2.5.18**, Adafruit GFX **2.0.0**, Adafruit BusIO **1.17.4**. mbedTLS is supplied with the ESP32 core. Install Arduino CLI and Python3; tests additionally need a GCC-compatible native compiler and Node.js. No toolchains or third-party sources are vendored here.

```powershell
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install "RadioLib@8.0.0" "Adafruit SSD1306@2.5.18" "Adafruit GFX Library@2.0.0" "Adafruit BusIO@1.17.4"
python tools/provision_keys.py
arduino-cli compile --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --warnings all --build-path release/.build/sender 01_NodeB_Sender/NodeB_Sender
```

Run commands from this `RAQIB` directory. Provisioning generates a random32-byte key, writes matching `secrets.local.h` files in both sketches, prints no key bytes and refuses to overwrite existing headers. Headers are ignored. There is deliberately **no usable public example key** and compilation without local provisioning fails. Share pair configuration only through a private channel. See [provisioning details](release/PROVISIONING.md).

Arduino requires the receiver sketch directory to match its name. Stage the receiver in an ignored build directory, including its local header:

```powershell
New-Item -ItemType Directory -Force release/.build/sketches/NodeA_Receiver | Out-Null
Copy-Item 02_NodeA_Receiver/*.ino release/.build/sketches/NodeA_Receiver/
Copy-Item 02_NodeA_Receiver/*.h release/.build/sketches/NodeA_Receiver/
arduino-cli compile --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --warnings all --build-path release/.build/receiver release/.build/sketches/NodeA_Receiver
```

The original unused sender helper warning remains documented. Build outputs/private headers must never be committed. Old reports reference retained local toolchain paths and build artifacts intentionally excluded from Git; use the installation commands and current release runner here instead.

For the secure dashboard: `python -m pip install -r requirements.txt`, then `python 03_PC_Dashboard/dashboard.py --port YOUR_RECEIVER_COM_PORT --baud 115200 --web 8765`. Open http://127.0.0.1:8765 locally. Avoid a port conflict with MARKAZ's separate server.

## Calibration and explicit mode selection

Serial is **115200 baud**, newline terminated. Replace placeholders with measured values:

```text
status
mount <MEASURED_HEIGHT_CM>
confirm
analog rain status
analog rain set falling <DRY_ADC> <WET_ADC>
analog rain confirm
analog soil status
analog soil set falling <DRY_ADC> <WET_ADC>
analog soil confirm
mic status
mic calibrate
mic status
mic confirm
link status
link preview
```

Use `rising` instead of `falling` when wet readings increase. Confirm water/analog proposals within60 s. Wait for quiet capture to be ready before `mic confirm`. Water mounting calibration is never automatic; legacy calibration is untrusted. Percent output needs operator-confirmed independent analog endpoints. Plate wetness is not mm/h, soil percent is not VWC and microphone dBFS is not dB SPL. See [water calibration](phase1/CALIBRATION.md), [analog calibration](phase2/CALIBRATION.md) and [acoustic calibration](phase3/CALIBRATION.md).

For a verified433 MHz secure pair: `link select secure`, `link band 433`, `link confirm`. For MARKAZ, first obtain/import its confirmed live profile using `phase5/configure_profile.py`, rebuild manually, then `link select markaz`, `link band 868`, `link confirm`. The band command acknowledges actual verified hardware; it does not set the imported MHz. `link off` disables TX and removes the saved selection, reporting storage failure. No automatic downgrade occurs.

Flashing preserves Preferences unless separately erased: an old confirmed mode may restore and transmit at boot. Use an isolated supervised setup before power/upload. No unattended flashing or RF test has been performed for this release. [Current flashing/configuration procedure](phase6/FLASHING_AND_CONFIGURATION.md) uses the exact implemented commands; replace its historical retained-CLI paths with your installed CLI when necessary.

## Automated tests

```powershell
python -B tools/test_release.py --cxx g++ --node node
# Complete reference-dependent validation on an authorized original workspace:
python -B tools/test_release.py --cxx g++ --node node --reference-workspace D:/OUED
```

The first command runs portable acquisition, scheduling, mode/persistence, Python/JS dashboard and provisioning checks. It explicitly reports unavailable reference checks as skipped. The second additionally reads the original MARKAZ parser/engine/dependencies and ZIP, verifies all3134 protected SHA-256 files/653 directories and runs the actual pipeline/alert-generation tests. It does not write to reference directories. The current Phase6 HMAC host adapter requires Windows CNG; non-Windows runs explicitly skip that layer. Test/build outputs remain ignored under `release/.build`.

Phase1 crypto invariants now compare the provisioned region with only the PSK declaration externalized; the original historical digest is retained. The release migration checked every other crypto-region byte against that normalized original before changing it. An original protected workspace and its dependencies are deliberately not published; do not report full reference testing when those layers were skipped.

## Phase summary and integration handoff

| Phase | Software-validated work |
|---|---|
| 1 | Explicit persistent ultrasonic mounting calibration; filtering, invalid states and zero-depth distinction |
| 2 | Independent ADC acquisition/calibration, relative normalization and diagnostics |
| 3 | INMP441 acquisition/DSP, digital quality/freshness and floor calibration |
| 4 | Independent scheduling, coherent snapshots, source timing and diagnostics |
| 5 | Explicit secure/direct modes, confirmed radio profiles, bounded JSON, sequence/age and async TX |
| 6 | Actual prediction/alert pipeline simulations, integrity closure and supervised bench readiness |

Release preparation changes only local key provisioning/test portability and documentation; it is not a new development phase. [Release results](release/RESULTS.md) supersede historical byte-for-byte source claims only for this documented provisioning change. Historical Phase1–6 reports remain evidence of the earlier milestones; their generated manifests are not a new release-source lockfile.

Start with [Phase6 results](phase6/RESULTS.md), [end-to-end evidence](phase6/END_TO_END_TESTS.md), [known limits](phase6/KNOWN_LIMITATIONS.md) and [readiness gates](phase6/INTEGRATION_READINESS.md). Teammates must complete electrical checks, real calibration, actual DIO1/BUSY/timeout and acquisition timing, RF collisions/range/occupancy, reception and real HARRIS output observation. Receipt is not playback or mechanical safety. No emergency-delivery guarantee or field approval is established.
