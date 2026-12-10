# RAQIB Phase 1 commissioning

Use the physical **Node B sender** USB port, 115200 baud, with newline enabled.
The receiver USB port feeds the Python dashboard and cannot calibrate RAQIB.
Only one program may open each serial port. `u` and `U` now require a newline;
the sender PRG button still toggles ultrasonic acquisition. LoRa continues.

1. Mount the HC-SR04 vertically and measure from its acoustic face to the
   installation's agreed zero-depth datum. This is the mounting height in cm,
   independent of current water. An echo from existing water is not a datum.
2. Send `mount 120.5` with your independently measured value. Check the echoed
   proposal. No calibration change or flash write happens at this step.
3. Send `confirm` within 60 seconds. Wait for **mounting height confirmed and
   saved**. Any invalid proposal cancels the pending proposal. A storage error
   leaves depth invalid; investigate and repeat commissioning.
4. Send `status`. It prints state, mounting height, raw and filtered distances,
   and depth. Allow three fresh reliable echoes after confirmation.
5. Restart the sender and check **confirmed mounting height restored**, then
   `status`. Height persists, but old measurements never persist: three new
   echoes are required. Verify depth against an independently measured target.

Accepted height: finite number within `water::Config.minCm..maxCm` (default
2..400 cm). Reject zero, negatives, NaN, infinity, trailing junk and values
outside this range. Proposals expire and are not stored. Confirmed calibration
uses one Preferences blob `raqib_us/cal_v1` with schema, height and integrity
check; exact size, schema, checksum and height are checked at boot. The check
detects malformed records; it is not a cryptographic authentication mechanism.

## Existing installations

`loratest/usbase` is never loaded or modified. Its automatic dry assumption
cannot establish a trusted mounting datum. Remeasure and follow the procedure
above, even if the old dashboard looked correct. Serial `b` is rejected with
help text; it cannot arm a next-echo calibration. Moving the probe or changing
the zero-depth datum requires another explicit `mount` / `confirm` cycle.
Reflashing without erasing NVS preserves the confirmed record. Erasing NVS
requires recommissioning. No sample, reboot, enable toggle or radio handshake
changes the mounting height.

## Measurement behaviour and diagnostics

Depth is `max(0, mounting_height_cm - median_distance_cm)` only when calibration
and measurements are valid. This is a datum-relative depth, not a flood alarm
or a classifier of the reflecting material. No environmental/radio redesign is
part of Phase 1.

| Wire status | Meaning | Depth validity |
|---|---|---|
| 0 | Disabled | Invalid |
| 1 | Echo timed out (30 ms pulseIn limit) | Invalid |
| 2 | Valid, clamped zero depth | Valid |
| 3 | Valid, positive depth | Valid |
| 4 | No confirmed mounting height | Invalid |
| 5 | Echo outside configured distance range | Invalid |
| 6 | Fewer than three fresh echoes, inconsistent echoes, or expired history | Invalid |

Uncalibrated takes precedence over measurement faults until commissioned;
disabled takes precedence while acquisition is off. Echo duration and raw
distance still diagnose a probe while uncalibrated. No echo has raw distance
unavailable. Out-of-range echoes retain their raw distance and echo duration.

The newest three in-range samples form the median window. A window is reliable
if its spread is at most 3 cm, or both consecutive steps have the same direction,
are at least 0.5 cm, and the smaller is at least one quarter of the larger.
This admits sustained rapid movement instead of demanding a flat surface.
A large isolated jump is pending/unreliable, never published as a false large
depth. A sustained abrupt change is accepted after three echoes at the new
level; median tracking of a sustained ramp lags one sample. Repeated coherent
false echoes can still look real. Nonuniform turbulent movement may remain
invalid; tune only after field evidence, without weakening fault signalling.

Timeouts, range failures, disable/enable and calibration changes discard filter
history. A sample gap over 3000 ms also clears it, including just before packet
publication. The trigger guard enforces 65 ms between trigger starts even if
other loop delays change. Existing 200 ms acquisition and ping delays remain;
radio waits can increase wall-clock latency. No bounded end-to-end flood
detection time is established by these software tests.

`water_level.h` contains the configuration (`minCm`, `maxCm`, `intervalMs`,
`staleMs`, `clusterCm`). Narrow the range for the verified installation; keep
the interval above 60 ms. The nominal range and timing come from the
[HC-SR04 module sheet](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf).
The near-field blind zone means water closer than the configured minimum
produces a fault, not a valid maximum depth. Keep the existing 5 V supply,
ECHO voltage divider and GPIO4/5 wiring.

## Unchanged transport and displays

Ping plaintext stays 56 bytes, encrypted ping 81 bytes, pong 33 bytes.
Status and valid remain at offsets 28 and 29. Signed distance x10 at offset
30 now consistently reports **raw** echo distance, including rejected echoes;
echo duration remains at 38. Signed depth x10 at 34 is -1 on every invalid
packet. Byte 51 remains reserved/zero. No filtered-distance field was added;
it is available only on sender serial. Both updated OLEDs display explicit
faults or valid depth, including valid zero. Receiver local probe mode remains
a separate raw-distance bench diagnostic, not a calibrated water-depth source.

Update the sender, receiver and Python dashboard together for the new status
labels. Receivers must require valid=1 and status 2 or 3; a depth number alone
is insufficient. Legacy readers must respect the validity byte and -1 wire
sentinel. Dashboard invalid depth is JSON null and displays a dash; raw
distance remains diagnostic. Missing/stale telemetry (3 seconds or disconnected
USB) also suppresses current depth. Historical samples retain their original
validity. A zero depth is displayed only for a valid measurement.

Security, handshake, replay checks, GPIOs and radio settings are unchanged.
MARKAZ's separate JSON contract is not implemented by this encrypted pair.

## Software checks and firmware compilation

From this bundle directory:

```text
python phase1/tests/run_tests.py --cxx <native-g++-path>
```

The runner builds/runs the actual portable header and actual sender calibration
functions with a simulated Preferences store, then checks Python handling,
wire layout, protected crypto/radio hashes, and out-of-scope file hashes.
Compiler DLL directories are added to PATH for child processes. It uses no
serial ports or physical boards.

For firmware, use the established compatible RadioLib dependency from the
original project, ESP32 Arduino core 3.x, Adafruit SSD1306/GFX/BusIO, and FQBN
`esp32:esp32:heltec_wifi_lora_32_V3`. Open the sender sketch in
`01_NodeB_Sender/NodeB_Sender` and keep `water_level.h` beside it. Arduino CLI:

```text
arduino-cli compile --fqbn esp32:esp32:heltec_wifi_lora_32_V3 01_NodeB_Sender/NodeB_Sender
```

For the receiver, Arduino IDE may offer to create the matching `NodeA_Receiver`
sketch folder; copy its existing .ino into that folder before using Arduino
CLI. The supplied receiver package folder is named `02_NodeA_Receiver`, so it
does not match the CLI sketch naming convention. Do not change radio APIs or
settings merely to accommodate a different RadioLib version. See RESULTS.md
for actual local build attempts and the remaining hardware checklist.
