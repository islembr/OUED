# Offline compatibility evidence

All final test subprocesses returned 0. Machine-readable commands/output are in `test-results.json`, text output in `validation.log`. No RF or physical sensor tests were performed.

## Actual authoritative parser

`tests/compatibility_test.cpp` includes protected `firmware/include/input.h`, `engine.h`, `json_guard.h` and existing protected ArduinoJson headers read-only. Executable/object files are produced in RAQIB. A test-local C++17 `std::clamp` shim and standard math name import support the existing GCC5 host compiler; no production reference file is edited or replaced.

| Scenario | Verified outcome |
|---|---|
| Valid zero/nonzero/rising water | Generated JSON accepted; actual Engine gives the correct cm depth, including zero |
| Four sensors valid | Percent soil/rain and negative dBFS accepted with exact field names |
| Water invalid | Null accepted and actual engine water unavailable |
| Analog missing/fault/provisional percent | Null accepted independently; filtered ADC alternative accepted without pretending percent calibration |
| Acoustic invalid/out of range | Null accepted; dBFS and explicitly mapped index profiles tested |
| Stale fields | Serializer ages actual snapshot sources and sends null; actual Engine source freshness expires |
| Filter delay | Irregular water/ADC samples retain actual oldest ages; packet source time includes those ages |
| Transport delay | Additional age transmitted; fields stale at expected arrival become null |
| Distance profile | Correct datum yields one receiver conversion; above-datum distance becomes null |
| Wrong units | Actual parser rejects negative dBFS supplied to index profile |
| Out-of-range values | Serializer converts invalid values to null rather than fabricated bounds |
| Malformed / oversized | Actual guard rejects missing fields, duplicates, array and 256-byte malformed input; bounded writer refuses insufficient capacity |
| Replay/old boot | Actual SourceGuard rejects duplicates and retired epochs |
| Seq exhaustion/reboot | UINT32_MAX accepted once; no same-boot wrap; new identity accepted and resets history |
| Timer rollover | 64-bit source timestamps beyond uint32 range accepted; Phase 4 rollover regressions pass |
| RF mismatch | Invalid frequency, unknown/disabled profile and wrong hardware-band selection refused |
| Simulated failure pacing | Airtime/attempt gate preserves quiet interval and consumed attempts; no immediate retry |

`tests/modes_test.cpp` compiles the **actual** `link_runtime.h` command/load code with test-only Serial, RNG and Preferences stubs. It verifies missing/wrong bands, expired proposal, successful secure/direct selection, persistence/restoration, corrupt records, changed profile fingerprint, storage open/write failure, explicit off and no implicit downgrade. It does not run an SX1262 state-machine or real NVS hardware. SPI/DIO1 timing, failed TX completion and physical mode switching remain hardware checklist items.

`tests/test_profile.py` verifies rejection of the actual disabled reference without writing the output header, whitelist/no-secret-copy behavior, fingerprint consistency, wrong frequency/BW/units/types/power/interval/freshness, datum/index mapping requirements. Synthetic enabled profiles are test fixtures only. No active MARKAZ deployment is claimed.

## Regression coverage

Phase 1 native acquisition scenarios and actual calibration-command/Preferences harness pass; eight Python invariant/dashboard tests pass, including SHA-256 crypto/radio invariants, GPIOs, packet offsets, invalid sentinels and scope. Phase 2 analog filtering/calibration/fault/recovery native tests plus three Python dashboard cases pass. Phase 3 acoustic 250/500 ms DSP, faults/calibration native tests plus two Python dashboard cases pass. Phase 4 schedules, stalls, snapshots, stale detection and wrap tests pass. All three embedded dashboard JavaScript suites pass.

Both production sketches and a synthetic active-profile sender compile with core3.3.12/RadioLib8.0.0; see RESULTS for byte counts. Secure algorithm/framing compatibility is validated by unchanged-region hashes and existing tests, not a physical encrypted exchange. Native parser/mode fixtures contain no cryptographic credentials. Staged firmware retains the original secure implementation locally; no keys are printed in logs or reports.

## Integrity evidence

Original per-file baseline: `phase1/baseline_hashes.json`. `run_validation.py` enumerates every protected file including hidden paths, compares exact path sets (detecting additions/deletions), compares SHA-256 bytes, and cross-checks the original `sentine-master.zip`. It never writes to the protected tree and does not invoke its build tools. All 3,134 protected files matched before implementation and before/after final test execution. `integrity.json` stores results. The separate preexisting internal MANIFEST `.gitignore` inconsistency already exists in the original ZIP; no reference repair is authorized or performed.
