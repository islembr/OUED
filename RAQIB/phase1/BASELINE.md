# Phase 1 baseline (before source edits)

Workspace inventory: the RAQIB bundle is `ESP32_LoRa_Project/ESP32_LoRa_Project`;
the separate MARKAZ/HARRIS project is `sentine-master/sentine-master`.
Archives at workspace root and `04_Archive_Older_Sketches` are historical inputs.
No AGENTS.md or Git repository was found. `baseline_hashes.json` records SHA-256
of every existing workspace file (including archives), without copying secrets.

- Active RAQIB sender: `01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino`.
- Test receiver: `02_NodeA_Receiver/NodeA_Receiver.ino`.
- Python dashboard: `03_PC_Dashboard/dashboard.py`; launcher alongside it.
- Original instructions: `GUIDE.txt`.
- MARKAZ contract: `../../sentine-master/sentine-master/RAQIB_INTERFACE.md`;
  related README, HARIS_INTERFACE.md, SOURCES.md, firmware and tests inspected
  through inventory and interface documentation. These files are out of scope.

Original acquisition: GPIO4 trigger, GPIO5 echo; pulseIn timeout 30 ms;
distance = echo / 58.2; first echo or serial `b` automatically becomes the
dry datum; positive `loratest/usbase` NVS float trusted at startup. No range
validation. Every nonzero echo marked valid immediately. Five samples used
only for a stability label, not a median; failures leave old samples behind.
Depth clamped to zero; unstable water often labelled terrain. A 200 ms delay
follows each reading, in addition to ping gap/radio work.

Wire baseline: 56-byte ping plaintext, 81-byte encrypted ping; 8-byte pong
plaintext, 33-byte encrypted pong. Offsets 28 status, 29 valid, 30 signed
distance x10 (4 bytes), 34 signed depth x10 (4), 38 echo microseconds (4).
Invalid distance/depth originally -1 on wire. Rain/soil at 42..50, reserved
byte 51, microphone at 52..55. Status 0 disabled, 1 no echo, 2 terrain,
3 water likely. Encrypted header/type/counter, AEAD, handshake and replay
handling must remain byte-for-byte unchanged.

Radio baseline: 433.92 MHz, BW500 kHz, SF6, CR4/5, sync 0x12, TX5 dBm,
preamble8. Existing GPIO assignments, all radio and crypto code are preserved.
Private key material exists in supplied sources; it is not reproduced here.

Integration finding: MARKAZ's documented passive UTF-8 JSON interface and
863–928 MHz board variant are incompatible with this encrypted polling pair.
Phase 1 does not bridge these protocols or alter MARKAZ/HARRIS.

No pre-existing RAQIB automated tests or reproducible build configuration
were present. No baseline hardware run was performed.
