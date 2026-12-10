# RAQIB rain and soil calibration

Calibrate the MH-RD rain plate and soil probe independently using the sender (Node B) USB serial port at **115200 baud**. Set the terminal to send a newline. The Phase 1 water commands still use `mount`, `confirm` and `status`. Analog commands start with `analog rain` or `analog soil`.

## Choose and record the endpoints

1. First check the supply, ground, and analog output voltage on the installed module. Use the `AO` output. Preserve rain GPIO2 and soil GPIO3, both ESP32-S3 ADC1 inputs. GPIO3 is also a boot strapping pin. Confirm the module does not prevent reset or boot. Attenuation extends the ADC conversion range and provides no input overvoltage protection. Check the exact module and board before wiring, particularly if the module is powered from 5 V. [Espressif GPIO guidance](https://docs.espressif.com/projects/esp-idf/en/v5.1.4/esp32s3/api-reference/peripherals/gpio.html) · [Espressif ADC guidance](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html)
2. Expose the probe to a repeatable dry reference. For rain, use a clean, dry plate in its installed orientation. For soil, use the intended soil and installation geometry at the chosen dry reference. Run `analog rain status` or `analog soil status` and record several stable **filtered** ADC counts. Repeat at a representative wet reference. Keep the wiring, supply, medium and exposure consistent between endpoints. Resolve `LOW_RAIL`, `HIGH_RAIL` or `UNSTABLE` before recording an endpoint.
3. Set the polarity from the measurements. Use `falling` when wet ADC counts are lower than dry counts. Use `rising` when wet counts are higher. Then propose and confirm one channel at a time. The numbers below illustrate the syntax. Substitute measured values.

   ```text
   analog rain set falling 3700 1450
   analog rain confirm
   analog soil set rising 800 3000
   analog soil confirm
   ```

4. Review the echoed endpoints before confirming. The proposal expires after 60 seconds. The sender reports the save and readback result and then collects a fresh filter window. Reboot and run each channel’s `status` command again to verify the saved record and polarity. Check the dry, wet and intermediate response separately on each probe.

Endpoint arguments are unsigned decimal ADC counts. With the current guard, usable calibration endpoints are **9–4086 inclusive** with at least **128 counts** between dry and wet. Equal, reversed for the chosen polarity, near-rail or out-of-range endpoints are rejected. A rejected `set` clears that channel’s pending proposal. The other channel’s calibration and pending proposal are unaffected.

## Recalibration and factory reset

| Command | Result |
|---|---|
| `analog rain status` / `analog soil status` | Reports calibration state, polarity, endpoints, latest raw ADC, median ADC, percentage and quality. `-1` marks a missing serial diagnostic field. |
| `analog <rain\|soil> set <falling\|rising> DRY WET` | Stages a replacement. The active calibration and persisted record remain in use until confirmation. |
| `analog <rain\|soil> confirm` | Saves and verifies the current proposal for that channel. Reconfirmation without a new proposal has no effect. |
| `analog <rain\|soil> reset` then channel-specific `confirm` | Restores and saves that channel’s provisional defaults. The other channel and Phase 1 mounting-height calibration are independent. |

Rain defaults are falling `3900 → 1300` and soil defaults are falling `3800 → 1200`. First boot with no record uses these **provisional** values. The values provide continuity for the original modules and should be checked on every installed probe. Operator-confirmed and explicitly reset records persist separately as `raqib_adc/rain_v1` and `raqib_adc/soil_v1`. The record has a version, endpoint values, polarity, confirmation state, and checksum. A corrupt or unreadable record yields invalid calibration rather than falling back to a usable zero. A failed save invalidates that channel’s percentages in the current run. If the old record survived, the next boot can restore it. Check `status` and recommission the affected channel if necessary. No sampling path writes calibration.

## Readings and diagnostics

The relative percentage is `100 × (filtered − dry) / (wet − dry)`, clamped to 0–100 and rounded to the nearest integer. Both polarities yield dry 0 and wet 100. `VALID` describes usable measurement quality. The separate calibration state is `PROVISIONAL` or `CONFIRMED`. These readings describe relative plate wetness and relative response of a soil probe. They provide neither rainfall rate in mm/h nor volumetric water content.

| Sender quality | What the firmware can establish |
|---|---|
| `WARMING` | The filter needs five fresh conversions after boot, a calibration change, a stale gap, or a conversion error. |
| `VALID` | At least a majority of the latest window agrees within the configured band around the median, away from ADC rails. Valid zero is possible. |
| `INVALID_CALIBRATION` | Endpoints, polarity, record integrity, or Preferences access failed validation. Raw and median diagnostics remain available when acquired. |
| `ADC_ERROR` | The ADC driver failed, or a result was outside 12-bit representation. A failed conversion supplies no raw count and clears the window. |
| `LOW_RAIL` / `HIGH_RAIL` | A majority is near one end of the ADC code range. The input may be clipped, legitimately near an endpoint, miswired, or faulty. The software cannot establish which. |
| `UNSTABLE` | The filter window lacks a majority within the agreement band. This can indicate noise, wiring issues, an irregular transition, or a floating input. |
| `STALE` | No new conversion attempt reached the sampler for more than 1 second. The latest raw diagnostic can remain visible. The percentage is unavailable. |

The nominal acquisition period is 50 ms per pair of channels. The defaults use an odd five-sample rolling median and require three non-rail values within ±500 counts of it. An isolated spike generally affects only the latest raw diagnostic. A sustained step can become valid on the third new sample. The worker skips missed slots instead of taking catch-up bursts. Its timing still depends on ESP32 scheduling and must be measured under traffic. The latest conversion time, raw count, median, percentage and quality are kept internally. The median may represent an earlier point in the window. Firmware settings are in [the ADC runtime](../01_NodeB_Sender/NodeB_Sender/analog_runtime.h).

Digital rail codes and instability can flag a suspect signal. An input that floats steadily to an in-range code can look valid, and a fixed in-range code can also be a stable environmental measurement. Guaranteed disconnection or stuck-output detection needs an electrical design that creates a known signature, such as a validated bias or diagnostic stimulus, or a separate presence/continuity signal. No software state claims the probe is disconnected.

Use the matched Phase 2 receiver and dashboard. They retain the original validity bits and suppress invalid percentages. The sender serial port is the source of the detailed quality reason, median and calibration state. The existing radio packet has no field for those diagnostics.
