# Remaining limits and radio/timing review

## Deployment and security

No confirmed active MARKAZ profile exists; production direct mode stays locked. Synthetic fixtures and previous synthetic live build logs prove compilation/processing only. A receiver that is disabled cannot be activated solely by RAQIB, under the protected read-only requirement. Thresholds, units, datum, references, acoustic window agreement and accepted warning latency are uncommissioned.

Plain RAQIB→MARKAZ JSON is unauthenticated and unencrypted. Sequence/boot checks are ordering hygiene, not identity proof. HARRIS HMAC does not authenticate RAQIB measurements. The original secure Node A mode remains separate and regression verified; no physical secure exchange was performed.

The single global SourceGuard is not an independent multi-node registry. Alternating multiple RAQIB boot IDs can retire legitimate sources. Do not claim multi-transmitter integration without a compatible unchanged deployment contract. The included HARRIS link diagnostic has no real display/voice/camera/barrier outputs; receipt does not prove execution.

## Phase 5 asynchronous radio path, inspected unchanged

| Path | Existing behavior | Hardware-dependent limit |
|---|---|---|
| Mode application | Explicit saved selection; no auto fallback; old direct TX finished/stopped, session/handshake reset | A packet already on air cannot be unsent; secure synchronous calls may delay switching |
| Radio init | Correct profile/band gating; TCXO1.8 V, DIO2 RF switch, explicit header, CRC/IQ; retry no faster than2 s | begin/SPI/BUSY/configuration are synchronous; actual latency not measured |
| TX initiation | Static packet buffer retained; startTransmit, no concurrent next packet | Start/BUSY/SPI may block inside driver; async does not imply every call is nonblocking |
| Completion | Polls DIO1; reads raw SX1262 TX_DONE; finishTransmit; counts missing-DONE/finish errors | No sender DIO1 ISR or captured completion time; DIO1 wiring, stale IRQ and BUSY failures require bench testing |
| Timeout | Estimated packet airtime+500 ms deadline; finish attempted on next service; no immediate retry | Cooperative deadline: a delayed main loop or flash write can postpone checking/abort; not a hard real-time500 ms bound |
| Failed start | Error count, finish/standby cleanup, consumed sequence and occupancy interval | Failed cleanup does not automatically prove radio recovery; next scheduled start may fail again; no automatic fallback/rekey to JSON |
| Acquisition | Services run between direct TX polls; ADC/I2S tasks independent; ultrasonic nominal100 ms | pulseIn echo wait, SPI, NVS and serial replies can stall main-task ultrasonic triggers; no measured maximum gap |
| Buffer/source age | Snapshot copied and re-aged; actual retained water/ADC sample ages; acoustic500 ms +60 ms DMA allowance | The 60 ms queue assumption and20 ms setup allowance require measurements under load |
| Transport age | Worst-case255-byte LoRa airtime +20 ms included in age_ms; stale-at-arrival sources null | Preview excludes that allowance; SPI/CPU delays beyond margin can understate arrival age; instrument before sign-off |

An all-null packet can be newly observed and accepted without valid water. The shared source time is the oldest contributing sensor/filter start, not a water-only center timestamp. Changes in the oldest contributor can conservatively delay sends or bias fitted timing slightly; the serializer suppresses non-increasing source times. This limitation follows from MARKAZ's single shared timestamp. Real acquisition/aggregation latency needs measurement.

## Occupancy and HARRIS coexistence

Direct RAQIB pacing reserves at least max(configured interval, ceil(air_ms*100/cap)+20) plus configured jitter, cap0.1–1%. An actual packet whose required spacing exceeds the nominal interval is blocked. Failures consume sequence and quiet time. Quiet state survives in-process mode switches but not power cycles. Repeated reboot traffic is not a persistent duty-cycle accounting solution.

No shared slots or collision avoidance guarantee exists. MARKAZ is half duplex and cannot receive while sending HARRIS alerts; RAQIB can collide with hello/ACK/urgent status traffic. MARKAZ's >=250 ms RX gap, own airtime cap, valid180 s hello window,30–180 s heartbeat plus jitter and remaining-source TTL constrain warning timing. The integration harness substitutes a next-TX slot, not a physical airtime measurement. Range, aggregate multi-node occupancy and worst-case warning delivery remain unknown.

## Sensor and test boundaries

Floating unplugged analog inputs and some disconnected microphone patterns can look plausible; software cannot reliably detect every unplugged sensor. Rail/ADC/quality flags detect particular abnormal states, not universal physical continuity. HC-SR04 surface/temperature/wind/foam effects and environmental suitability require physical checks. Relative plate percent is not mm/h, soil percent is not VWC, and dBFS is not dB SPL.

The HMAC backend adapter tests real HMAC through Windows CNG with a known-answer vector; it does not execute ESP32 mbedTLS or actual HARRIS hardware. Synthetic thresholds/mounting/units are not site approval. No full MQTT/browser/network end-to-end test or physical timing measurement is claimed by this phase. Previous protected validation documents describe their own earlier tests, not new results here.

Static RAM excludes runtime heap/stack/DMA usage. The existing unused getI32LE helper warning remains; it was not removed from the protected secure region. No production firmware change was needed for the feasible offline readiness work.
