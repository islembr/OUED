# RAQIB acoustic noise-floor calibration

The sender reports absolute digital level in dBFS with or without a stored baseline. A confirmed baseline additionally enables a relative reading in dB above or below the observed background. Both are digital quantities. A physical sound pressure measurement requires acoustic calibration against a known reference.

Open the sender's USB serial port at 115200 baud with a newline terminator. Keep the installed microphone in its normal position and choose a quiet, stable background appropriate to the installation. Use the current acquisition window and airflow protection that will be used in service.

1. Send `mic status` to check that acquisition is valid and free of clipping or faults.
2. Send `mic calibrate`. Allow the current window to pass, then keep conditions stable for eight successive windows. This takes about 2–2.25 seconds at 250 ms or about 4–4.5 seconds at 500 ms.
3. Send `mic status` again. Review `proposal_dbfs` and send `mic confirm` within 60 seconds of the proposal becoming ready. A pending or rejected capture cannot be confirmed.
4. Check `mic status` after reboot. It should report the retained `floor_dbfs`. A valid acoustic window also shows `relative_db = dbfs − floor_dbfs`.

Each captured window must be valid, unclipped, and between −100 and −20 dBFS inclusive. The eight rounded levels must span at most 6 dB. The proposal is their arithmetic mean in dBFS. A read error, overrun, out-of-range level, unstable window series or 10-second collection timeout rejects the calibration. The bounds are commissioning defaults and can exclude unusually quiet or loud sites. Digital zero is a valid low acoustic reading and is below the permitted calibration floor.

To replace a stored reference, repeat `mic calibrate` and `mic confirm`. To clear it, send `mic reset` followed by `mic confirm` within 60 seconds. The explicit confirmation is the only action that writes or removes the versioned `raqib_mic/floor_v1` Preferences key. Proposals remain in RAM. A failed persistence operation is reported, and no new reference is activated. Recheck calibration if the installation, microphone, window length or physical shielding changes.
