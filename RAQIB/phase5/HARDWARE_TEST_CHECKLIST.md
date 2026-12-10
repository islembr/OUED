# Hardware and RF commissioning — not performed

These are remaining supervised requirements, not reported test results. No unattended flashing or live operational test traffic is authorized by the offline validation result.

- Establish an already enabled MARKAZ deployment and its exact active radio/configuration evidence. The supplied disabled reference cannot receive. Do not edit MARKAZ/HARRIS to resolve this blocker.
- Verify actual Heltec ESP32-S3 board RF variant, 433 versus high-band matching network, antenna tuning/load, supply, local permitted frequency/power/EIRP/channel use. Software band acknowledgement cannot detect incompatible RF hardware.
- Verify existing GPIO wiring: water TRIG4/ECHO5 with safe ESP32-S3 input voltage conversion, rain AO2, soil AO3 with <=3.3 V inputs, INMP441 BCLK6/WS7/DIN41, and unchanged Heltec radio/OLED assignments.
- Repeat first boot locked, secure/direct selection, missing/wrong band, expired confirmation, NVS write/remove failures and power-cut/reboot persistence tests. Ensure no RF emission before successful confirmation and no automatic downgrade.
- Complete Phase 1 mounting calibration, empty terrain, stable/gradual/rapid rise, isolated echo, disconnected/out-of-range sensor and recovery checks. Confirm secure invalid sentinel versus zero and direct null versus zero in the real receiver display/log.
- Complete independent rain/soil endpoint commissioning, rail/floating/disconnect behavior, spikes, real changes and reboot persistence. Match MARKAZ rain references/polarity to actual selected units. Relative plate wetness is not rainfall intensity; soil percent is not VWC.
- Validate I2S signal alignment, actual digital dBFS scale, silence/clipping/noise, DMA overrun/recovery and physical acoustic correlation. If using index, validate quiet/strong mapping and receiver reference endpoints. No dB SPL or rainfall estimate is established.
- Measure main-loop/service gaps and ultrasonic trigger interval during radio init, async start/finish/timeout, mode switches and flash commits. Measure worker stack high-water marks, heap and DMA behavior; verify the assumed <=60 ms retained audio queue and 20 ms TX setup allowance. Increase conservative timing margins on RAQIB if measurements exceed assumptions.
- Verify direct generated frame bytes/length/no NUL, exact RF parameters, actual time on air, per-attempt sequence/age, receive-side stale policy and calibration/datum epoch reset. Test cadence versus occupancy for maximum realistic payload; avoid forced reboot traffic bypassing uptime-only quiet state.
- In an isolated RF bench setup, verify DIO1 TX_DONE, disconnected/failed radio, bounded abort, no retry flood, reconnection and acquisition continuation. TX completion alone is not receive ACK.
- Revalidate original secure Node A handshake, authenticated exchange, encrypted telemetry/pong and packet-limit/timeout rekey on the proper RF variant. Direct JSON must not require Node A or expose secret material.
- Exercise half-duplex collisions, lost packets, competing nodes, repeated reboot and MARKAZ↔HARRIS hello/ACK/heartbeat/warning activity. Observe warning latency/TTL/expiry and held-warning recovery without changing protected firmware. No guaranteed warning delivery follows from offline tests.
- Clarify acceptable end-to-end detection/warning latency, sensor reference thresholds, real active interval/stale budget, permitted aggregate occupancy, number of RAQIB nodes, physical mounting datum and required treatment of RF forgery. If unchanged MARKAZ cannot support those requirements, record the blocker rather than modifying it.

Readiness: software validation completed; active deployment profile and physical/RF validation pending. Phase 6 was not implemented or authorized by this checklist.
