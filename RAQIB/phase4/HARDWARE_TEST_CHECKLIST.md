# RAQIB Phase 4 hardware checklist

Physical tests remain pending. Use the matched RAQIB bench pair and validated GPIOs. Record firmware hashes and the actual radio channel authorization before any RF test.

- [ ] Measure ultrasonic trigger intervals with an oscilloscope during normal traffic, lost pongs, handshake and rekey. Confirm at least the 65 ms sensor guard, the 100 ms target when cooperative service is available, and correct missed-slot counters across long synchronous calls.
- [ ] Capture per-source ages and performance records for several minutes. Measure ADC conversion durations and rain/soil intervals near 100/250 ms, OLED transfers near 500 ms, and microphone completion near 500 ms. Record maximum jitter, missed slots, minimum heap and task stack high-water marks.
- [ ] Cause a probe timeout, an ADC read fault, acoustic short read and DMA overflow using a safe fixture or debugger. Check independent invalidation, unchanged wire fault sentinels, and recovery after fresh filter windows. Confirm faulted water never becomes a valid zero depth, and invalid analog percentages do not become valid dry values.
- [ ] Confirm each calibration while other acquisition is active. Check NVS retention after reboot, that no pre-calibration ADC conversion enters a new filter, that acoustic relative baseline remains distinct from dBFS, and that radio remains authenticated after the flash operation.
- [ ] Exercise partial and overlong serial commands, continuously supplied serial data, and repeated PRG button edges. Check one command per service, reliable 30 ms button debounce, no accidental calibration and continued acquisition. Record any UART-induced blocking from legacy response logs.
- [ ] Stop main servicing with a debugger and keep ADC/I²S workers running, then reverse this using a controlled test fixture. Verify per-source staleness and source timestamps. Retransmit an old stored snapshot in a host harness and confirm its source time remains unchanged.
- [ ] Power-cycle and restart each node independently. Check fresh internal boot identity, sequence initialization, no restored measurement data and the normal handshake/rekey recovery. Simulate uint32 timer rollover in software and record that the tests pass.
- [ ] Compare actual RTT and packet loss against Phase 3 at the same radio profile. Exercise worst-case echo timeouts during radio polling and watch watchdog and DMA counters. Determine whether main-task ultrasonic stalls need an interrupt-based capture in a later RAQIB phase.

Use the Phase 1–3 hardware checklists for sensor-specific electrical, range, mounting datum, ADC and I²S checks. Software tests establish state and scheduling arithmetic only. Field suitability and response deadlines need installation measurements.
