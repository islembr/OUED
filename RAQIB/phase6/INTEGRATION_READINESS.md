# Integration readiness decision

**GO for supervised preparation and offline replay. NO-GO for unqualified live integration or field deployment.** Phase6 offline work is complete; physical integration remains unproven.

| Gate | State | Evidence / requirement |
|---|---|---|
| Protected source/config/dependencies | PASS |3134 original SHA-256 files and653 directory paths match baseline/ZIP; no additions/deletions |
| Phase1–5 software regression | PASS | All existing suites rerun successfully, secure invariants and default locked-mode commands included |
| Parser compatibility | PASS, synthetic profiles | Actual unchanged parser accepts generated numbers/nulls and rejects malformed/out-of-range/missing fields |
| Prediction and warning policy | PASS, synthetic scenarios | Actual Engine normalization,2/8 cm/min rise,17/2 min ETA, overflow, stale holding, replay/reboot and recovery assertions |
| Alert construction/scheduling | PASS, host adapters | Exact sendHaris and actual signed-frame codec; real CNG HMAC backend known-answer checked; no RF transport |
| Production firmware compilation | PASS | Sender479596/29512, receiver411016/26384 program/static RAM bytes; pinned toolchain; one existing warning |
| Active deployment profile | BLOCKED | No confirmed live profile; receiver example/fallback disabled and units unknown |
| Unit/datum/policy/acoustic agreement | BLOCKED | Developer must confirm references/thresholds,500 ms versus suggested1 s audio, actual cadence/occupancy and node count |
| Electrical/calibration/sensor accuracy | NOT RUN | Bench wiring, voltage/scope, independent references, real failures and reboot/power tests required |
| Radio completion/timeout/recovery | NOT RUN | Actual DIO1/BUSY/driver behavior, scheduling delays and RF occupancy need measurement |
| MARKAZ/HARRIS RF warning path | NOT RUN | Already enabled paired nodes, receipt/TTL/status and actual output observation; no delivery guarantee |
| Field/security acceptance | NOT APPROVED | Plain JSON unauthenticated, prototype sensors and physical warning/controller validation outstanding |

## Required handoff for the supervised test

Return the sanitized answers in MARKAZ_DEVELOPER_QUESTIONS.md, including an authoritative already-active profile and policy/physical hardware evidence. Supply the actual RAQIB board(s), appropriate RF antenna/load and isolated channel, correctly powered sensors/divider, measured calibration targets, scope/logic analyzer/voltage meter as available, and the operators who own the already configured MARKAZ/HARRIS. Set accuracy/timing/loss acceptance limits and log formats before beginning.

Follow FLASHING_AND_CONFIGURATION and BENCH_TEST_PROCEDURE manually; do not use synthetic compile fixtures or assume a flash clears old mode/calibration. If the receiver is not already enabled elsewhere, or the requested integration needs multi-source reception/units/thresholds/radio settings absent from the unchanged implementation, record the blocker. Only RAQIB may change.

No physical flashing, RF transmission, activation of a deployment profile, network service startup or protected build/config regeneration occurred in Phase6. No physical integration success or emergency delivery guarantee is claimed.
