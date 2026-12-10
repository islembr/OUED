# RAQIB Phase1–6 release preparation

Date:2026-12-10. Target:https://github.com/islembr/OUED, branch `release/raqib-integration`. This is release preparation, not Phase7 or field approval.

## Repository and scope

The original `D:/OUED` workspace and RAQIB source directory were not Git repositories. `git ls-remote` and an isolated clone confirmed the GitHub repository was empty: no commits, branches, remote RAQIB or teammate files existed to reconcile. A clean orphan release branch was created in a clone inside RAQIB's ignored local `release/github/OUED` directory. No protected directory was initialized or reorganized. No existing remote history was rewritten, no force push used and no default-branch merge requested. Only the release branch is created; an empty GitHub repository can designate its first branch as its default without a merge. No additional main branch was invented.

The repository distributes a single `RAQIB/` directory and a root overview/ignore/line-ending policy. It contains current sender/receiver and portable headers, dashboard, Phase1–6 tests and calibration/interface/readiness/hardware documents, historical validation evidence, provisioning tools and professional README. MARKAZ/HARRIS are referenced, not copied.

## Secret provisioning change

Both current sketches contained a matching hardcoded PSK. It was migrated **unchanged locally** into ignored `secrets.local.h` files, replaced in published sketches by an include. Original private key files, older sketches and existing build artifacts were retained locally and excluded. No key bytes were printed or published.

`tools/provision_keys.py` generates a fresh random32-byte private key for a new matched pair, creates both local headers, prints no bytes and refuses to overwrite existing configuration. The two published example headers deliberately fail compilation rather than supply a usable default/example PSK. Private provisioning instructions explain pair synchronization, interruption/rotation handling and firmware-extraction risk. A compile without private provisioning intentionally fails; never use a public test key to satisfy it.

Before migration the exact historical crypto hash was verified. A normalized original region with only the key declaration/comment externalized was compared byte-for-byte against the updated region. Phase1 invariants retain the old historical digest and add the provisioning-specific region digest; cryptographic algorithms, PSK symbol/type, binary framing, RF settings, GPIOs and rekey logic remain unchanged. Tests now use that explicit provisioning digest. Workspace scope tests can target the original protected reference tree through OUED_WORKSPACE; proprietary/local copies are not fabricated for a standalone clone.

## Validation

- Full release runner passed **20 subprocess invocations**, zero optional-reference skips, both in the original RAQIB source and the exported release checkout. This includes every Phase1–5 suite, Phase6 actual parser/SourceGuard/Engine/snapshot/alert-generation cases and two provisioning tests. The Windows CNG host adapter checks actual HMAC with a known-answer vector; no production HARRIS key is used.
- Native tests compile with `-Wall -Wextra -Werror`. Existing secure-region/radio/GPIO/wire checks passed with the documented provisioning normalization. No test was changed to bypass measurement behavior or alter protected requirements.
- Both production sketches recompiled successfully for Heltec ESP32-S3, core3.3.12 and RadioLib8.0.0 after externalizing the PSK. Sender:479596 program bytes/29512 static RAM. Receiver:411016/26384. Identical resource usage to Phase6. The existing unused sender getI32LE helper warning remains; receiver has no sketch warning.
- Protected verification matched all **3134 original SHA-256 files** and **653 directory paths**, with zero added/deleted/modified files or added/missing directories, plus the original ZIP contents. Final pre-push verification is also performed locally. No protected sources, configs, documentation, dependencies or directory contents are staged.
- Actual Git index blobs are audited before commit for known local private material in raw/hex/base64/byte-array representations, private-key/token/embedded-URL patterns, hardcoded sketch PSKs, private paths, binaries, build/dependency directories, large files, unmerged entries and embedded repositories. The known private key did not match any staged content. Audit covers every staged file; it is not a mathematical guarantee against every unknown secret format.
- Git diff whitespace check passed with explicit LF text normalization (Windows batch working copies can use CRLF). Every staged RAQIB file is compared with its approved source export. No file exceeds1 MiB; largest is the original baseline-hash evidence JSON (about649 KiB).

`validation-summary.json` provides the portable public test/build/integrity summary. Complete local release logs and staged audit inventory remain outside the commit; historical Phase1–6 reports/logs are included. Earlier source manifests describe their original milestones and are superseded for the explicitly documented provisioning/test-portability changes. Use the current README and `tools/test_release.py` rather than historical machine-specific closure/build paths.

## Exclusions and retrieval

Excluded without deleting originals: all `.build`/`.pio` caches, toolchains/downloaded dependencies, virtual environments, node_modules, bytecode, local key/deployment files, old sketches/private key text, duplicate archives, databases, temporary output and compiled firmware/images. Firmware images contain provisioned key material and must not be published.

```sh
git clone --branch release/raqib-integration https://github.com/islembr/OUED.git
cd OUED/RAQIB
python tools/provision_keys.py
python -B tools/test_release.py --cxx g++ --node node
```

Supply `--reference-workspace PATH_TO_AUTHORIZED_ORIGINAL_WORKSPACE` for complete original MARKAZ integration/integrity checks. Without it, the runner explicitly marks those layers unavailable; do not claim they ran. The Phase6 HMAC backend is Windows-specific and explicitly skipped on other hosts. Install the pinned firmware dependencies described in README before compiling. Share local pair headers privately only.

## Handoff limitations

No physical hardware was flashed, no radio was activated or tested, and no live MARKAZ/HARRIS integration is claimed. The existing MARKAZ reference is disabled/unconfirmed, has no selected live frequency and unknown sensor units. An authoritative already-active receiver profile, agreed units/datum/thresholds/cadence/acoustic window and compatible RF hardware/antenna are still required. Plain MARKAZ JSON is unauthenticated/unencrypted; offline compatibility is not field approval. Follow Phase6's supervised bench procedure and obtain separate evidence of actual HARRIS receipt/display/voice behavior.
