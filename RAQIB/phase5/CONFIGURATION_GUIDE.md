# Operator configuration

Production starts TX locked, while all Phase 1–4 acquisition/calibration commands remain available. Do not use the compile-only fixture or choose a guessed frequency. No hardware has been flashed by this phase.

## Existing secure pair

Verify that RAQIB and its Node A are the appropriate 433 MHz RF variants with suitable antennas and an authorized channel/power. Through the sender's newline-terminated serial console:

```text
link select secure
link band 433
link confirm
link status
```

Confirmation must occur within 60 seconds of selection. This restores the original secure radio settings and handshake. The verified selection persists after reboot. A high-band board cannot be made into a verified 433 MHz board with a software command.

## Existing live MARKAZ deployment

The workspace's disabled example cannot be used. Obtain an operator-authorized copy of the **already active** supported MARKAZ JSON profile, read-only. It must have version3, board `heltec_wifi_lora_32_V3`, test_mode=false, radio_confirmed=true, known frequency, known sensor units, exact RF parameters and stale/expected interval settings. Do not edit MARKAZ/HARRIS or generate their configuration. If no enabled external deployment exists, stop with the documented blocker.

Generate only RAQIB's `markaz_profile.h`:

```powershell
python phase5/configure_profile.py 'PATH_TO_EXISTING_ACTIVE_PROFILE.json' --interval 40 --airtime-percent 1 --jitter 0.25
```

The numbers above illustrate the tool syntax, not an approved deployment. `--interval` must equal the receiver expected interval when configured. RAQIB requires `(interval+jitter)*3+6.5 < stale_seconds`, interval1–60 s, jitter0–1 s and airtime cap0.1–1%. The generator validates RF flags/bounds and known units and copies only whitelisted nonsensitive settings. It never writes its input or any protected file. For index sound, provide the separate explicit `raqib_dbfs_index_mapping` object with `quiet_dbfs`/`strong_dbfs` in the RAQIB-side input copy; never add it to a protected receiver file. For distance, confirmed datum/range must match RAQIB commissioning.

Rebuild the sender with the pinned toolchain. A changed generated profile invalidates the old MARKAZ selection. After supervised deployment and verification of the actual high-band board/antenna/channel:

```text
link select markaz
link band 868
link confirm
link status
link preview
```

The `868` acknowledgement covers only the operator-verified high-band hardware family; the exact frequency remains the imported profile, not the text of this command. JSON mode explicitly displays no authentication/encryption. Confirm sensor units, calibration and receiver policy references independently; successful parsing cannot establish correct flood policy or sensor installation. If airtime budget blocks transmission, do not raise occupancy blindly or modify the receiver: reassess whether that unchanged deployment can support a safe RAQIB-only schedule.

## Inspection and reset

`link status` prints active mode/radio readiness, profile fingerprint, telemetry boot/next sequence, next permitted attempt, attempts/errors, estimated last airtime and MARKAZ radio parameters; secure mode additionally prints its active RF parameters. `link preview` shows the bounded JSON snapshot if compatible and monotonic; it sends no RF and consumes no sequence. With a locked/invalid profile or unchanged old source it reports that preview is unavailable.

Existing `status`/water commands, `analog status`, `sound status` and five-second `[PERF]`/`[SCHED]` diagnostics show validity, freshness, acquisition delays and faults. Phase 1/2/3 calibration instructions remain authoritative. Raw/filtered values and fault details are local diagnostics, not extra JSON fields.

`link off` disables TX, cancels proposals and removes saved mode selection. Read any NVS failure message; failure to remove a stored record means persistent disable is not guaranteed. No sensor calibration is erased by selecting/off-changing communication modes.

Offline reproduce:

```powershell
python phase5/run_validation.py
python phase5/stage_active_build.py
```

The validation runner uses the retained Windows native compiler and Node paths, performs original baseline/ZIP checks, and writes all outputs in RAQIB. Native/ESP32 compilers may require approved unrestricted execution due to the sandbox's Windows DLL relocation error. Never replace real MARKAZ parser tests with mocks. The staging command produces a synthetic active-profile build fixture only, explicitly marked DO NOT FLASH.

Firmware build command (from RAQIB), substitute sender/receiver staging paths as appropriate:

```powershell
phase3/.build/cli/arduino-cli.exe compile --config-file phase3/.build/config.yaml --fqbn esp32:esp32:heltec_wifi_lora_32_V3 --warnings all --build-path phase5/.build/sender 01_NodeB_Sender/NodeB_Sender
```

Receiver sketch is staged in `phase5/.build/sketches/NodeA_Receiver` solely to satisfy Arduino's folder-name rule. Active-profile compile-only sender is in `phase5/.build/compile_only/NodeB_Sender`. Keep build artifacts inside RAQIB and do not run protected firmware's generators or build commands.
