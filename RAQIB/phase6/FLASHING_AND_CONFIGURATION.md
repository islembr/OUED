# Supervised RAQIB flashing and configuration

These are operator instructions, not actions performed by this phase. Work from `D:OUEDESP32_LoRa_ProjectESP32_LoRa_Project`. Never flash MARKAZ/HARRIS or run their setup/configure/flash scripts. Obtain the external already active receiver profile before direct RF work.

## Before power or upload

Identify the exact physical board, correct RF variant/load/antenna, authorized isolated test channel, actual USB COM port and existing NVS state. Flashing normally preserves Preferences: an earlier valid secure/direct selection can restore and transmit at boot. **Do not assume a newly flashed production image guarantees no RF if NVS already contains a confirmed selection.** Use an isolated RF setup appropriate for that board before power-up; with an operator present issue `link off` and verify clearing succeeded. Do not use uncontrolled restarts as an RF test.

Close serial monitors. Choose the COM port for the RAQIB board. The examples below use `$raqibPort` which the operator must set to the actual port. No erase-all-flash procedure is required or authorized by this guide.

## Build and manually upload RAQIB

```powershell
$raqibCli = '.\phase3\.build\cli\arduino-cli.exe'
$raqibConfig = '.\phase3\.build\config.yaml'
# Set this to the identified RAQIB USB port, not a guessed port:
$raqibPort = 'REPLACE_WITH_ACTUAL_COM_PORT'
& $raqibCli compile --config-file $raqibConfig --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --warnings all --build-path .\phase6\.build\sender .\01_NodeB_Sender\NodeB_Sender
# Supervised manual step only, after the isolated RF/electrical preflight:
& $raqibCli upload --config-file $raqibConfig --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --port $raqibPort --input-dir .\phase6\.build\sender .\01_NodeB_Sender\NodeB_Sender
& $raqibCli monitor --config-file $raqibConfig --port $raqibPort --config baudrate=115200
```

CLI upload/monitor flags were verified against the retained CLI help; upload was not executed. Use Arduino Serial Monitor at115200 baud with newline line ending if preferred. If bootloader entry fails, the operator may use the physical BOOT/RESET sequence for this exact board and reidentify the enumerated COM port. Do not mix up receiver/Markaz USB devices. Receiver firmware is compiled/staged at `phase5/.build/sketches/NodeA_Receiver`; use only with the intended original secure pair. Never flash `phase5/.build/compile_only` synthetic fixtures.

## Exact current serial commands

| Purpose | Implemented command |
|---|---|
| Water diagnostics | `status` |
| Propose measured mounting height | `mount <cm>` then `confirm` within60 s |
| Toggle ultrasonic enabled | `u` (inspect status after each toggle) |
| Analog diagnostics | `analog rain status`, `analog soil status` |
| Rain endpoints | `analog rain set falling <DRY_ADC> <WET_ADC>` or `rising`, then `analog rain confirm` within60 s |
| Soil endpoints | `analog soil set falling <DRY_ADC> <WET_ADC>` or `rising`, then `analog soil confirm` |
| Analog provisional reset | `analog rain reset` then `analog rain confirm`; same for soil |
| Microphone diagnostics | `mic status` |
| Quiet-floor capture | `mic calibrate`, wait for ready according to `mic status`, then `mic confirm` |
| Microphone reset | `mic reset` then `mic confirm` |
| Link diagnostics / local JSON | `link status`, `link preview` |
| Disable transmission | `link off` |

Angle-bracket parameters are placeholders: replace with measured values, without angle brackets. Endpoint polarity must match dry-to-wet direction and accepted minimum span; rejected proposals must not be confirmed. Analog reset deliberately restores provisional defaults, not a newly confirmed physical calibration. Water legacy `b` calibration is disabled. Calibration commands are independent from link-mode confirmation.

Correction to earlier guide wording: current code implements **`mic status`**, not `sound status`, and **`analog rain status` /`analog soil status`**, not bare `analog status`. This guide extracts commands from current sender/runtime code.

## Explicit modes

For the original verified433 MHz secure pair, in an authorized isolated setup:

```text
link select secure
link band 433
link confirm
link status
```

For an already active confirmed high-band MARKAZ deployment: copy its sanitized public profile into a RAQIB-side file, then run the Phase5 generator (this writes only RAQIB's header), rebuild the production sender and perform the supervised upload. Use the exact receiver interval, not the illustrative value:

```powershell
python -B phase5/configure_profile.py 'PATH_TO_SANITIZED_ACTIVE_PROFILE.json' --interval RECEIVER_INTERVAL_SECONDS --airtime-percent VERIFIED_CAP --jitter VERIFIED_JITTER_SECONDS
```

After confirming correct hardware/antenna/actual profile/channel:

```text
link select markaz
link band 868
link confirm
link status
link preview
```

The `868` command acknowledges a verified high-band hardware family; exact MHz comes from the imported profile. The supplied disabled example must be refused. Every new selection clears band acknowledgement; confirmation expires60 s after selection. A changed generated fingerprint invalidates saved MARKAZ selection. No auto-downgrade occurs. `link off` failure to clear NVS is explicitly reported and means stored selection might restore after reboot.

OLED distinguishes MARKAZ JSON/no authentication, secure encrypted binary and TX LOCKED. `TX DONE` means local radio completion, never delivery ACK. Inspect attempts/errors/next_ms/air_ms and `[PERF]`/`[SCHED]` age, validity, loop/radio durations and missed ultrasonic slots. Preview sends no packet and consumes no sequence; it omits runtime transport age and may differ in validity from the arrival-aged frame.
