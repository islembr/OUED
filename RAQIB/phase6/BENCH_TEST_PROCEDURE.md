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
