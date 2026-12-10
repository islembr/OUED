# RAQIB Phase 4 timing analysis

## Sampling and freshness

| Module | Nominal interval or window | Filter | Local stale limit |
|---|---:|---|---:|
| Ultrasonic | 100 ms | Existing three valid echo median and trend check | 1,000 ms |
| Rain ADC | 100 ms | Existing five-code median and majority agreement | 1,500 ms |
| Soil ADC | 250 ms | Existing five-code median and majority agreement | 1,500 ms |
| INMP441 | 500 ms | Existing incremental DC-corrected RMS/peak | 1,000 ms |
| OLED | 500 ms | Most recent central snapshot | Per-source limits above |
| Performance serial | 5,000 ms | Current snapshot plus timing counters | No measurement timestamp refresh |

The ultrasonic target exceeds its 65 ms trigger guard. Rain accepts a sustained change after approximately three new samples, or about 300 ms. Soil uses a slower cadence suitable for soil response, giving about 750 ms for three new samples. Both require five samples at startup and after a cleared history, approximately 400 ms for rain and 1,000 ms for soil when acquisition begins immediately. The microphone uses the requested approximately 500 ms window, keeping Phase 3 DSP and calibration semantics. Its baseline capture now takes eight windows plus the skipped partial-first window, approximately 4–4.5 s. Defaults are engineering settings requiring field evaluation.

Schedules maintain phase and count skipped slots. A delayed worker takes one new measurement, not a catch-up burst. A single 1,500 ms main-task radio stall at the 100 ms ultrasonic period skips 14 slots and records 1,400 ms maximum scheduling delay in the native simulation. Separate ADC scheduling simulations over 1,000 ms produced eleven rain samples and five soil samples, including the immediate initial sample. These are simulated timing results, not measurements from a board.

## Remaining blocking operations

- `pulseIn()` remains bounded to 30 ms. This bounds an ultrasonic acquisition but can delay main-task polling. The ADC and I²S workers can execute independently. A source over 1 s old is invalidated before use.
- RadioLib `transmit()` and `readData()` remain synchronous. Their actual durations are recorded around ping TX and the complete handshake. Handshake polling retains its 1,500 ms deadline and pong polling retains the original airtime-based minimum 800 ms deadline. Acquisition service and a 1 ms yield run between polling checks. Key generation, proofs and cryptographic operations still execute synchronously.
- OLED/I²C transfers are synchronous and occur at most twice per second. ADC one-shot reads retain driver timeouts and errors. I²S reads retain a 40 ms limit, six DMA descriptors and fault recovery from Phase 3.
- NVS reads and confirmation writes block their caller. Flash cache activity can delay all tasks or DMA consumers. The maximum latency remains hardware-dependent. ADC generation checks prevent mixing calibration epochs, and acoustic overruns are invalidated.
- Startup retains a 500 ms serial grace period, a 100 ms OLED power wait and an indefinite fatal-crypto diagnostic loop. Radio init retry intervals and final startup settling now service acquisition. The normal 200 ms inter-ping gap and the former 200 ms ultrasonic dwell are retained as a cooperative 400 ms pacing budget when ultrasonic mode is enabled (200 ms when disabled).
- Existing serial radio logs and command responses may block when buffers fill. Added performance output uses a rate limit and incremental available-space checks. No logs contain keys or credentials.

## Diagnostics and coexistence limits

`[PERF]` reports current per-source ages, free heap, maximum loop residence and observed radio duration. `[SCHED]` reports maximum acquisition intervals and duration, schedule delay and missed-slot counters for water, rain and soil, plus acoustic fault/overrun counters, maximum service duration and maximum OLED transfer duration. Values use microseconds unless labelled otherwise. They are live runtime observations only when firmware is running on a physical board. Loop residence includes radio waits and is not an exclusive CPU execution time.

Cooperative servicing improves sampling during radio polling and pacing. It cannot guarantee 100 ms ultrasonic sampling across synchronous RadioLib calls, crypto, Preferences or USB stalls. Poll handling may be delayed by a 30 ms echo timeout or a display transfer, within the existing radio receive deadline. Frame bytes, counters, replay behaviour, rekey limits and modulation settings are preserved. Exact wall-clock ping/pong timing can therefore change. Phase 5 should evaluate an interrupt/timer-based ultrasonic capture or a bounded dedicated acquisition worker if measured gaps violate the installation requirement. That would be a RAQIB-side change requiring measured stack, heap, RF collision and watchdog validation.
