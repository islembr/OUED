# Authoritative MARKAZ interface

Sources reopened for Phase 5: `phase1/MARKAZ_COMPATIBILITY.md`, Phase 4 RESULTS/ARCHITECTURE/TIMING_ANALYSIS, and protected `sentine-master/sentine-master/{config/example.json,firmware/include/config.example.h,firmware/include/input.h,firmware/include/json_guard.h,firmware/include/engine.h,firmware/src/main.cpp}` and existing profile/validation documentation. These references were not modified, built or regenerated. The native compatibility test includes `input.h` and its actual ArduinoJson dependency directly from the protected tree, with build outputs only inside RAQIB.

## Compatibility matrix

| Requirement | Authoritative MARKAZ | RAQIB Phase 5 response |
|---|---|---|
| Enabled receiver | Supplied example unconfirmed/disabled; no active profile | Locked production profile; live interoperability blocker |
| RF | Exact configured channel and SX1262 settings, explicit header, max 255 bytes | Separate imported MARKAZ profile; existing secure 433.92 MHz profile preserved |
| Message | Flat JSON; four required sensors; supported optional metadata | Eight bounded keys; no binary/handshake in MARKAZ mode |
| Soil / rain | Configured ADC or percent units, generic unknown accepted but semantically incomplete | Explicit known-unit requirement; filtered ADC or confirmed relative percent |
| Water | Depth cm, or distance cm with receiver datum and accepted envelope | Depth directly; distance only when receiver datum matches confirmed RAQIB mounting height |
| Sound | dBFS or index with configured reference endpoints | dBFS directly; index only with explicit RAQIB dBFS mapping |
| Invalid fields | Required names may have JSON null | Null per invalid source; never invalid zero or -1 depth |
| Age | `age_ms` unsigned integer <= receiver stale limit | Oldest contributing filter sample, transport allowance; stale sensor fields null |
| Identity | Optional metadata, but once sequenced no legacy downgrade | Always boot/seq/ms/age; increasing source time and per-attempt sequence |
| Receiver replay guard | Strictly increasing seq and source ms within boot; last 8 retired boot IDs rejected | New random boot epoch on reboot, seq exhaustion, mode switch or water datum change |
| Expected interval | Configured 1–60 s if supplied; stale 5–180 s, >=3 expected intervals | Import exact expected interval; conservative extra age/jitter budget; airtime may block unsustainable profiles |
| Authentication | No RAQIB application MAC/encryption in JSON parser | Explicit unauthenticated mode; separate secure standalone retained |
| HARRIS route | MARKAZ owns authenticated warning/ACK exchange | No RAQIB imitation of HARRIS traffic, no ACK invented, sparse telemetry/no retry burst |

MARKAZ role fields, when present, must be `type=telemetry`, `src=raqib`, `dst=markaz`; they are optional and omitted to reduce airtime. Unknown additional diagnostics are not required or relied upon. Null water clears trend and produces unavailable water; it can hold an existing warning according to MARKAZ policy. Fresh packet reception is not equivalent to valid water. Complete silence eventually gives `raqib_stale`, and is not evidence of safety. Null sensor values cannot communicate a specific failure reason; detailed quality stays local.

## Shared MARKAZ/HARRIS channel

HARRIS authentication is a separate MARKAZ↔HARRIS HMAC challenge/ACK protocol. RAQIB neither receives those credentials nor participates. MARKAZ transmits only after a valid hello, with hello/ACK windows of 180 s and at least 250 ms since last radio reception. Its own TX occupancy is capped at configured airtime percentage (example 1%), with `ceil(air_ms*100/cap)+20 ms` spacing. Heartbeat is configured 30–180 s (example 60 s) with 0–499 ms jitter. When HARRIS is enabled, max-255-byte status airtime guard spacing must fit <=120 s; warning TTL is limited by remaining RAQIB freshness.

RAQIB has no shared clock, reserved slot or carrier guarantee. Its interval plus small jitter and occupancy gate reduce channel use; they do not reserve airtime for an urgent warning. LoRa is half duplex: MARKAZ can miss RAQIB while warning HARRIS, and simultaneous packets can collide. No successful RF TX status establishes reception or warning playback. Reboot-driven traffic, competing nodes, deployment intervals, legal aggregate occupancy and HARRIS latency need bench and field validation.

If the unchanged deployment has incompatible units/datum, no enabled receiver, a physically incompatible board/channel, or RF settings whose airtime cannot meet its fixed cadence/freshness, stop and report a blocker. Do not modify reference profiles to make tests pass. Sensor reference endpoints and hazard thresholds also require an operator-confirmed physical installation; parser acceptance alone does not validate policy calibration.
