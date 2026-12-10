# RAQIB Phase 4 acquisition architecture

## Entry architecture audit

Before Phase 4 edits, the main sender loop acquired one ultrasonic echo with a 30 ms pulse timeout, then delayed 200 ms. It serviced serial once per radio round trip, with a 30 ms button debounce delay and an unbounded drain of the serial input. Radio transmit was synchronous. Handshake receive waited up to 1,500 ms, and pong receive waited at least 800 ms. Both receive waits yielded for 1 ms but performed no main-loop sensor work. A 200 ms ping gap and retries delayed the next echo further. Startup radio retries delayed 2 s each. Crypto key generation and proofs ran synchronously. Three ultrasonic samples therefore had a radio-dependent interval. NVS writes from calibration commands blocked the main task, with no measured maximum duration.

Rain and soil shared a 50 ms worker. ADC read duration depended on the driver, with no runtime timing counters. Calibration replaced each channel under a critical section after Preferences writes. Sampling occurred outside the lock, so a conversion started under old calibration could be submitted to the new filter. Microphone capture had a separate 250 ms window worker with 40 ms bounded reads and a 300 ms settling period after restart. DMA overrun and read faults were detected. Its snapshots used a critical section, but calibration provenance was read separately from acoustic data. Serial reports read module state independently.

OLED transfers ran synchronously on each link outcome. Their I²C duration was unmeasured. Module snapshots individually protected ADC and acoustic state, while water was owned by the main loop. There was no single snapshot creation timestamp, per-source metadata or common freshness policy for consumers. The sender assembled its packet by reading the modules at different points. The radio and crypto implementations were the Phase 3 versions at entry, with the authenticated binary bench pair and matching receiver.

This entry audit was written before implementation. Timing numbers are configured bounds, not hardware measurements. Entry source hashes are recorded in `entry_hashes.json` without copying credentials or key material.

## Implemented ownership and data flow

```mermaid
flowchart TD
  A[ADC worker wakes every 10 ms] --> B[Rain 100 ms and soil 250 ms]
  B --> C[Locked channel filters and calibration generations]
  D[I2S capture worker] --> E[500 ms DSP window and locked result]
  F[Main acquisition service] --> G[Ultrasonic 100 ms with 30 ms timeout]
  C --> H[Main-owned immutable sensor snapshot]
  E --> H
  G --> H
  H --> I[Existing encrypted binary encoder]
  H --> J[OLED refresh every 500 ms]
  H --> K[Rate-limited diagnostics]
  L[Radio waits and pacing] --> F
```

The existing two workers are retained. ADC and I²S wait independently of the main radio task, which is their demonstrated benefit. Ultrasonic acquisition is cooperative and main-task-owned. It runs from the regular loop, handshake/pong polling and radio idle gap servicing. Each service yields to FreeRTOS during waits. No new task is created.

Each module publishes a complete result under its existing short critical section. The ADC snapshot copies both readings, timestamps, calibration and timing together. A calibration generation is captured before conversion and checked before submission, so a conversion straddling a calibration change is discarded. Acoustic snapshots include a complete window, calibration metadata and overrun state. The main task alone assembles and consumes the central value. It never mutates an earlier snapshot held by a caller. Modules can have different acquisition times, so the snapshot represents a consistent collection of latest results, rather than a simultaneous four-sensor physical measurement.

`acquisition_state.h` defines the rollover-safe schedules, timing counters, freshness policy and snapshot representation. `sourceMs` records actual acquisition completion and `createdMs` records collection time. ADC and water code that still requires 32-bit millisecond arithmetic uses elapsed unsigned subtraction. Extended timestamps use the ESP32 monotonic microsecond clock divided by 1,000. A per-boot random 16-character identity and internal snapshot sequence are ready for a future adapter. A sequence rollover generates a new identity. This metadata is internal and does not consume radio payload bytes.

Serial processing is bounded to 64 available bytes and one completed command per service, with no wait for the rest of a line. Button debounce uses a 30 ms elapsed-time state machine. Preferences confirmations still write synchronously on the main task, with errors retaining the earlier fail-closed behaviour. `show()` queues display text and `serviceDisplay()` writes it on the 500 ms schedule. Performance messages are formatted every five seconds and drained in at most 64-byte chunks when UART buffer space exists. Legacy radio and command response logs still use their existing serial calls.
