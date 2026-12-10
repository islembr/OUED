# Deployment configuration findings

The only supplied operator-style configuration is protected `config/example.json`. Protected `config/local.json`, `config/private.json` and `firmware/include/local_config.h` are absent. `VALIDATION.md` explicitly describes its successful live firmware build as using synthetic radio/network/sensor settings. Build logs, examples, test database and synthetic tests are not evidence of active deployment. `deployment-evidence.json` records file hashes and safe whitelisted configuration values, without credentials.

| Parameter | Available authoritative evidence | Deployment status |
|---|---|---|
| Radio enabled | example radio_confirmed=false; fallback RADIO_ENABLED=false | Disabled/unconfirmed |
| Frequency | example null; fallback 868 MHz | No selected live frequency |
| BW/SF/CR | example125 kHz /7 /4/5 | Example only |
| Sync/preamble | example0x12 (8-bit RadioLib) /8 symbols | Example only |
| CRC/IQ/header | example CRC=true, invert_iq=false; firmware explicit header | Exact live flags need confirmation |
| Power/TCXO/switch | example+5 dBm; firmware TCXO1.8 V, DIO2 switch | Deployment power/variant unconfirmed |
| Sensor units | humidity/raindrop/water_level/rain_sound all unknown | Cannot commission conversions |
| Interval/stale | expected interval null; stale90 s | No confirmed cadence |
| HARRIS | example disabled | No demonstrated alert peer |

Protected software supports frequency863–928 MHz subject to real RF hardware, BW125/250/500, SF5–12, CR4/5–4/8, preamble6–65535, sync0–255 and power−9..+14 dBm. These bounds do not authorize a frequency/power or establish antenna compatibility. Original secure standalone is still 433.920 MHz/BW500/SF6/CR4/5/sync0x12/preamble8/+5 dBm. A 433 front-end cannot be assumed suitable for high-band MARKAZ.

## Contract that is established

One flat JSON object <=255 bytes; required `humidity`, `raindrop`, `water_level`, `rain_sound`, each numeric in configured unit range or null. Soil/rain: ADC0–4095 or relative percent0–100; water: depth cm0–400 or distance cm with datum/range; sound: dBFS−120..0 or explicit index0–100. RAQIB refuses Unknown-unit direct profiles even though MARKAZ can store unknown-unit raw input. No rainfall mm/h, soil VWC or dB SPL is inferred.

RAQIB always supplies boot, sequence, source ms and age_ms. Same boot needs strictly increasing seq and source ms; metadata cannot downgrade to bare JSON. MARKAZ retains eight retired IDs and clears history on new source epoch. Packet age must be <= configured stale limit. Local RAQIB latest-source limits are water1000 ms, ADC1500 ms and sound1000 ms, independent of receiver aggregate stale timeout.

`phase5/configure_profile.py` accepts only a confirmed supported live profile, exact expected cadence when specified, interval1–60 s, jitter0–1 s, cap0.1–1%, and `(interval+jitter)*3+6.5 < stale_seconds`. Runtime additionally blocks a packet if actual airtime cannot sustain that cadence. Existing receiver policy may be stricter, especially with HARRIS enabled. Do not invent faster RF settings or change receiver stale policy to pass.

## Confirm before bench transmission

Obtain a sanitized copy/hash/version of the already active receiver profile and confirmation it matches the actual firmware, all RF flags and physical variant/antenna, accepted sensor units and reference polarity, mounting datum/overflow/hazard thresholds and hysteresis/recovery policy, acoustic aggregation/reference requirements, cadence/stale and permitted occupancy, enabled HARRIS peer and its expected warning latency. No credentials or HARRIS key should be requested in this chat or placed in reports.

The RAQIB 500 ms DC-removed dBFS window differs from the interface document's suggested one-second RMS. The unchanged parser/engine cannot inspect window duration and accepted the 500 ms output offline; whether the deployment specifically requires one second remains an agreement question, not a demonstrated production match. Do not silently change acoustic acquisition in this readiness phase.
