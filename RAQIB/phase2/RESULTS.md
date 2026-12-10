# RAQIB Phase 2 results

Rain and soil now have independent ADC filtering, calibration, persistence and measurement validity. The sender reports the latest raw count, median count, relative percentage, calibration state and quality. The receiver and dashboard suppress unavailable percentages while preserving raw diagnostics. These are relative measurements. The Phase 1 water acquisition, encrypted link, packet layout, GPIOs and RF configuration remain in place.

## ADC and calibration

The sender uses ADC1 one-shot conversions on rain GPIO2 and soil GPIO3. It keeps 12-bit codes (0–4095) and the maximum attenuation setting, now using the ESP-IDF `ADC_ATTEN_DB_12` name for the setting formerly selected by `ADC_11db`. Calling the driver directly lets RAQIB distinguish a conversion error from a returned raw code of zero. The code retains raw counts, with no automatic conversion to calibrated millivolts. [Espressif ADC one-shot driver](https://docs.espressif.com/projects/esp-idf/en/v5.1/esp32s3/api-reference/peripherals/adc_oneshot.html)

A periodic FreeRTOS worker samples both inputs every 50 ms nominally, independent of LoRa handshake and reply waits. There are no new delays in the radio loop. Each channel uses a configurable odd rolling window (default five), a median, and a majority agreement check at ±500 counts. The default keeps a coherent change after three consistent samples, while a single spike is kept in the raw diagnostic without changing a stable median appreciably. A conversion error or a gap over one second clears the window before reuse. Board timing and jitter remain to be measured.

On first boot the original code endpoints are available as **provisional** calibration. A separate `analog rain` or `analog soil` proposal and confirmation saves a validated dry/wet pair and polarity in Preferences. The calibration state reports provisional, operator-confirmed, or invalid. The reset also requires proposal and confirmation. Phase 1’s `mount`/`confirm` path uses its separate state and NVS record. See [calibration commands](CALIBRATION.md) and the [hardware checklist](HARDWARE_TEST_CHECKLIST.md).

## Binary interface and MARKAZ compatibility

All offsets below refer to the existing 56-byte ping plaintext and all two-byte quantities are little endian. The encrypted ping remains 81 bytes and the pong 33 bytes. Byte 51 remains zero. The legacy validity bits now describe usability of the corresponding reading.

| Offset | Preserved field | Phase 2 behaviour |
|---:|---|---|
| 42 | Rain raw ADC | Most recent raw code, or `0xFFFF` when no code is available. |
| 44 | Rain percentage | Rounded relative plate wetness 0–100 when valid. Invalid is `0xFFFF`. |
| 46 | Soil raw ADC | Most recent raw code, or `0xFFFF` when no code is available. |
| 48 | Soil percentage | Rounded relative soil response 0–100 when valid. Invalid is `0xFFFF`. |
| 50 | Sensor flags | Bit 0 rain valid, bit 1 soil valid. Other bits remain unused. |

The updated receiver requires the appropriate validity bit, a raw code within 0–4095, and a percentage within 0–100. This catches inconsistent packets, including a zero value with the validity bit clear. Valid dry readings still display `0%`. Invalid or stale percentages display a dash and appear as JSON `null` in the local dashboard API. Raw rail codes can still be inspected. Use a matched Phase 2 pair and dashboard. Older displays that ignore the validity bits may show `65535%` for a fault. A legacy sender asserts both bits on every analog read, so its electrical faults cannot be inferred by a Phase 2 receiver.

The binary layout does not carry median counts, sample age, calibration provenance or individual fault reasons. Those are available on the sender via serial diagnostics or in its internal model. The existing flag bits safely carry valid/unavailable information without consuming reserved space. Provisional readings can be usable and set the validity bit. A future adapter should preserve calibration and quality distinctions internally and use receiver-supported fault fields once the target contract is confirmed.

The unchanged MARKAZ parser expects mandatory `humidity` for the soil probe and `raindrop` for the rain plate. With configured `adc` units it accepts numbers 0–4095 and with `percent` units it accepts 0–100. `null` is accepted as unavailable. `unknown` accepts finite numeric raw data with absolute value no greater than 1,000,000 but does not select a unit or give the measurement a calibrated meaning. For a future RAQIB-only adapter, send the filtered ADC count for `adc`, or the bounded relative percentage for `percent`, only when locally valid. Invalid values should become JSON `null`, including the wire sentinel `0xFFFF`. For `raindrop`, verify that the unchanged MARKAZ configuration’s dry/wet references match the published scale. MARKAZ derives relative wetness from its configured references. It does not accept rainfall-rate inference from these readings. [Phase 1 compatibility audit](../phase1/MARKAZ_COMPATIBILITY.md) · [MARKAZ parser](../../../sentine-master/sentine-master/firmware/include/input.h) · [MARKAZ unit configuration](../../../sentine-master/sentine-master/configure.py)

## Automated validation

- **Phase 2 native C++**, with `-std=c++11 -Wall -Wextra -Werror`. Passed dry, wet, intermediate and clamped relative values in both directions, rejected reversed and invalid endpoints, noisy samples, isolated rail spike, sustained rapid steps, persistent low/high rail, conversion failures, stale recovery, millis rollover, invalid records and independent persistence through simulated reboot. The test uses the actual Preferences record read/write helpers with an in-memory store.
- **Phase 2 dashboard**, three Python checks and one embedded JavaScript check passed. They cover valid zero, independence of the validity bits, inconsistent values, unavailable sentinels, diagnostics and transport staleness.
- **Phase 2 binary probe**, a temporary native check executed the sender and receiver’s actual field expressions. It passed valid dry zero, independent validity, rejection of an invalid zero, invalid raw and percent sentinels, and the existing reserved byte.
- **Phase 1 regression**, both native executables, eight Python checks and the JavaScript display test passed. This covers Phase 1 acquisition and calibration, protected crypto/radio invariants, existing wire offsets and GPIO assignments, dashboard validity and the workspace file hash audit.

To rerun from the RAQIB bundle using a native GCC-compatible C++ compiler:

```text
g++ -std=c++11 -Wall -Wextra -Werror -I 01_NodeB_Sender/NodeB_Sender phase2/tests/analog_sensor_test.cpp -o analog_sensor_test
./analog_sensor_test
python phase2/tests/test_analog_dashboard.py
node phase2/tests/dashboard_test.js
python phase1/tests/run_tests.py --cxx <native-g++-path>
node phase1/tests/dashboard_test.js
```

On Windows invoke the `.exe` as appropriate and add the compiler’s DLL directory to `PATH` if required. These tests use neither the ADC hardware nor a LoRa radio. Real NVS retention, board timing, analog behaviour and RF interoperability remain pending.

## Firmware builds

The isolated build uses the validated Phase 1 environment, Arduino CLI 1.4.1, ESP32 Arduino core 3.3.12 and RadioLib 8.0.0. Adafruit GFX 2.0.0, SSD1306 2.5.18 and BusIO 1.17.4 archive hashes matched the Arduino library index. The board is `esp32:esp32:heltec_wifi_lora_32_V3`. Both builds use `--warnings all`. The receiver is staged under a matching `NodeA_Receiver` sketch folder. See the [Phase 1 rebuild commands](../phase1/RESULTS.md#firmware-compilation).

Both sketches compiled and linked successfully with exit code **0**. Both application image headers identified ESP32-S3 chip ID `9`.

| Target | Program storage of 3,342,336 bytes | Static RAM of 327,680 bytes | Warnings |
|---|---:|---:|---:|
| Sender | 471,540 | 28,112 | 1 |
| Receiver | 410,932 | 26,384 | 0 |

Generated application images were 471,696 bytes for the sender and 411,088 bytes for the receiver. Their SHA-256 digests were respectively `de6c62d72185cf4bcec352e0bd86861fb68ac69e6765669238a496974968a818` and `07d844f6da3b1e4f6a241284a0db08228db1c5ba621738e8f1690d84aecefac5`. Temporary build output and the isolated toolchain were removed after validation. No firmware was flashed.

The unused receiver `dcm` variable was removed because its OLED water page only uses depth. The sender’s unused `getI32LE` helper is in the protected Phase 1 crypto/packet serialization section and does not affect functionality. It remains in place to keep the protected hash invariant.

## Files modified inside RAQIB

| File | Purpose |
|---|---|
| `01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino` | Hooks up ADC acquisition, separate serial commands and existing packet fields. |
| `01_NodeB_Sender/NodeB_Sender/analog_sensor.h` | Portable calibration, record validation, filter, timing and measurement quality. |
| `01_NodeB_Sender/NodeB_Sender/analog_runtime.h` | ESP32 ADC worker, Preferences and sender diagnostics. |
| `02_NodeA_Receiver/NodeA_Receiver.ino` | Validates analog values and updates relative wetness/moisture OLED pages. |
| `03_PC_Dashboard/dashboard.py` | Fail-closed analog display and API, stale checks and relative units. |
| `GUIDE.txt` | Replaces obsolete compile-time analog calibration instructions. |
| `phase2/tests/analog_sensor_test.cpp` | Analog and persistence simulations. |
| `phase2/tests/test_analog_dashboard.py` | Analog API normalization tests. |
| `phase2/tests/dashboard_test.js` | Analog browser display test using the embedded script. |
| `phase2/RESULTS.md`, `phase2/CALIBRATION.md`, `phase2/HARDWARE_TEST_CHECKLIST.md` | Results, procedure and pending physical validation. |

## Known limitations and reference integrity

The channels can detect repeated near-rail codes, unsupported signal spread, missing conversions, stale readings, and invalid settings. A legitimate reading at a rail may be unusable for normalization even with a functioning probe. A disconnected ADC input can float into a stable and plausible range. Software also cannot distinguish a genuine stable in-range signal from a stuck output with certainty. The hardware checklist describes electrical tests and potential independent presence diagnostics.

MARKAZ and HARRIS are authoritative and read-only. No Phase 3 work, microphone redesign, MARKAZ transport adapter or radio setting change was made. Phase 1’s [protected baseline](../phase1/baseline_hashes.json) remains the reference for the integrity check.

The before/after audit found **3,134 matching protected files**, with zero missing, added, or modified paths. Each file matched its Phase 1 SHA-256 and the corresponding entry in the original `sentine-master.zip`. The canonical inventory SHA-256 remained `a08331e47d61a57393c8eabe261b42c67152c909041e2ddb162bf8eab7d84eeb`. Both original workspace archives and the Phase 1 water acquisition header also retained their confirmed hashes.
