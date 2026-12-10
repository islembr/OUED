# MARKAZ JSON schema and sensor meanings

One flat UTF-8/ASCII JSON object, <=255 transmitted bytes, no NUL terminator. Writer capacity is 256 including its local terminator. Overflow rejects the entire packet. Numbers use at most three fractional digits; this formatting precision is not sensor accuracy. The unchanged JSON guard accepts up to 16 unique unescaped ASCII keys (1–32 characters); nested structures, duplicate keys and concatenated objects are rejected.

| Field | Type/range sent | Meaning |
|---|---|---|
| `humidity` | null or 0..4095 ADC /0..100 percent | Soil filtered ADC or confirmed relative moisture; not scientific VWC |
| `raindrop` | null or 0..4095 ADC /0..100 percent | Rain plate filtered ADC or confirmed relative wetness; not mm/h |
| `water_level` | null or 0..400 cm | Configured depth, or compatible measured distance |
| `rain_sound` | null or −120..0 dBFS /0..100 index | Digital acoustic level; not dB SPL or rain intensity |
| `boot` | 1..16 alphanumeric, `_` or `-` | Random 16-character acquisition/transmission epoch |
| `seq` | integer 1..4294967295 | Monotonic attempt counter within epoch |
| `ms` | integer 0..9007199254740991 | Oldest contributing source time in 64-bit uptime milliseconds |
| `age_ms` | unsigned integer <= receiver stale limit | Source/filter age plus conservative transport allowance |

The first four names are mandatory even when values are null. MARKAZ accepts optional `water_ok`; RAQIB uses null directly. Numeric negative sentinels are forbidden for depth, even with `water_ok=false`, because numeric range validation precedes that flag. The existing secure packet retains its own −1 water sentinel plus valid/status bytes and UINT16_MAX analog sentinels/flags; those bytes are never interpreted as direct JSON.

Example produced and accepted by the actual parser:

```json
{"humidity":30,"raindrop":20,"water_level":0,"rain_sound":-40,"boot":"testboot1","seq":1,"ms":9000,"age_ms":1010}
```

This is a test example with zero transport allowance. Runtime increases age for the configured RF path. Valid zero depth remains numeric zero. For missing calibration, no echo, unreliable/out-of-range water, stale data or disabled water, send `water_level:null`. Invalid/rail/unstable ADC and unavailable acoustic fields are independently null. An all-null packet reports a current fault observation; it does not make an old valid measurement fresh or clear an existing warning. Internal fault codes, raw readings and calibration provenance remain available locally; MARKAZ's schema cannot distinguish individual null causes.

## Conversions and calibration

ADC output is filtered counts, not voltage or raw instantaneous ADC. Percent output requires operator-confirmed Phase 2 endpoints; provisional normalization is not published as a calibrated percent. ADC mode can expose a valid filtered count with provisional calibration, but cannot prove physical wetness. Operator verification of MARKAZ rain dry/wet references against the actual sensor and selected units is required; a conflicting endpoint direction or unknown reference makes environmental interpretation uncommissioned even if parsing succeeds. Soil percent is relative to its own independent calibration.

Depth is `max(0, confirmed_mounting_height - filtered_distance)` and is transmitted directly in depth mode. In distance mode, send filtered measured distance only when receiver datum equals RAQIB height within 0.01 cm, within configured receiver limits and <= datum; MARKAZ performs its one depth conversion. A distance above datum is null rather than a fabricated datum value or negative depth. No automatic migration of unconfirmed water calibration occurs.

dBFS uses Phase 3's validated digital amplitude convention without subtracting the stored noise floor. Digital-zero/nonpositive RMS and invalid acoustic quality become null. Index requires explicit RAQIB-only quiet/strong dBFS endpoints: `clamp(100*(dbfs-quiet)/(strong-quiet),0,100)`. This is an engineering index, not a rain classification. Receiver sound quiet/strong references must be meaningful in its selected units; the adapter cannot scientifically calibrate them.

## Freshness and epochs

The serializer copies the coherent snapshot, reevaluates sensor freshness at expected arrival, and preserves each sensor's invalid state. Latest-source stale limits remain 1000 ms water, 1500 ms rain/soil and 1000 ms sound. The shared `ms` is the minimum of actual retained water/ADC filter-window start times and the conservative acoustic start (completed minus 500 ms window and up to 60 ms DMA). Startup underflow saturates to zero. This deliberately ages every contributing field by the oldest source because MARKAZ has no per-field time. Filter age can be greater than latest-source age; `age_ms` reflects that, rather than claiming a median is instantaneous.

If every field is null, the actual local observation time is used. A valid contributing source that is too old, a non-increasing source timestamp within the epoch, an invalid profile/identity or overflow suppresses the packet; the next attempt waits the normal interval. Sequence is consumed once an RF start is attempted, including failures. Preview consumes nothing. At UINT32_MAX a new random boot ID is created before the next send; no sequence wrap within a boot is sent. Reboot, explicit mode transitions and water datum/confirmation changes renew the epoch. The independent Phase 4 diagnostic snapshot counter is not the telemetry attempt counter. `esp_timer_get_time()/1000` supplies 64-bit uptime; per-filter uint32 elapsed ages are wrap safe. There is no Unix/wall-clock timestamp or synchronized radio slot.
