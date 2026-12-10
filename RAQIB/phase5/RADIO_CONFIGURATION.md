# Radio profiles and channel occupancy

There is no confirmed active MARKAZ frequency in this workspace. The following distinguishes authoritative example/fallback values from a deployment. `configure_profile.py` refuses the supplied disabled example.

| Parameter | MARKAZ example/fallback | Secure standalone (unchanged) |
|---|---|---|
| Frequency | JSON null; fallback 868 MHz but RADIO_ENABLED=false | 433.920 MHz |
| Bandwidth | 125 kHz | 500 kHz |
| Spreading factor | 7 | 6 |
| Coding rate | 4/5 | 4/5 |
| Sync | 0x12 | 0x12 |
| TX power | +5 dBm | +5 dBm |
| Preamble | 8 symbols | 8 symbols |
| CRC / IQ / header | Enabled / normal / explicit | Original RadioLib setup unchanged |
| TCXO / switch | 1.8 V / DIO2 RF switch | Original Heltec setup unchanged |
| Payload | <=255 bytes, no terminating NUL | Original encrypted 81-byte ping /33-byte pong and handshakes |

For direct mode, RAQIB imports frequency 863–928 MHz, BW125/250/500 kHz, SF5–12, CR4/5–4/8, sync0–255, preamble6–65535, CRC and IQ flags, explicit header, power−9..+14 dBm from a confirmed supported live profile. These are software-validator bounds, **not permission to use every channel**. Band confirmation `868` denotes the high-band deployment family, including a verified 915 MHz variant where appropriate; it does not prove that every antenna/front-end covers the entire software range. Secure mode requires the 433 MHz hardware path. Mode switching cannot retune an incompatible RF matching network or antenna.

Radio GPIOs remain Heltec NSS8/SCK9/MOSI10/MISO11/RST12/BUSY13/DIO1=14; board Vext/OLED and all sensor pins are unchanged. Verify the actual board marking, module front end, antenna tuning and regional variant independently before confirming either band. Never transmit without the correct antenna/load.

Before physical RF testing, the operator must identify the deployment country, permitted channel/sub-band, equipment authorization, EIRP including antenna gain, permitted power, duty/occupancy or channel-access requirements and site restrictions. No country-specific legal compliance is asserted by this software. The 1% engineering cap is not a universal regulatory authorization.

## Timing

Direct TX uses RadioLib 8 `getTimeOnAir(payload_size)` in microseconds, rounded up to milliseconds. It reserves at least `max(interval_ms, ceil(air_ms*100/cap_percent)+20)` plus 0..jitter_ms. Cap is configurable 0.1–1%. A packet is blocked if its required occupancy interval exceeds the configured cadence. Failed start/completion attempts consume sequence and quiet time; there are no immediate retries or diagnostic radio packets. Quiet time is retained across in-process mode changes; it is not an NVS duty-cycle ledger across power cycles. Avoid repeated restarts during RF operation.

Standard LoRa illustrative SF7/BW125/CR4/5/preamble8/explicit/CRC airtime is about 189.7 ms at 112 payload bytes, and 399.6 ms at 255 bytes. At a 40 s cadence this is about 0.47% and 1.00% before the 20 ms guard. The 255-byte worst case therefore fails that exact cadence cap slightly, while typical shorter frames can pass. RadioLib's runtime estimate for the actual configured packet decides; an imported slow SF profile may be refused by the airtime gate even when other RF parameters match.

The direct path initiates TX asynchronously, polls DIO1/raw SX1262 TX_DONE, then finishes or aborts at estimated airtime+500 ms. Sensor services continue between polls. SPI setup, radio init/recovery and Preferences writes remain synchronous; the secure path intentionally retains its existing blocking handshake/TX operations. The JSON age includes worst-case 255-byte airtime plus a 20 ms software allowance, and sensor validity is reevaluated for that expected arrival. That allowance is an engineering estimate requiring physical timing validation; no hard real-time bound is claimed.
