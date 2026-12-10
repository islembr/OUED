"""Generate only RAQIB's whitelisted receiver profile. Never edit reference files."""
import argparse
import hashlib
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "01_NodeB_Sender/NodeB_Sender/markaz_profile.h"


def checked_profile(config, interval, airtime, jitter):
    if config.get("test_mode") is not False or config.get("radio_confirmed") is not True:
        raise ValueError("An active confirmed live receiver profile is required")
    if config.get("board") != "heltec_wifi_lora_32_V3" or config.get("version") != 3:
        raise ValueError("Unsupported receiver profile version or board")
    def numeric(key, low, high):
        value = config.get(key)
        if type(value) not in (int, float) or not math.isfinite(value) or not low <= value <= high:
            raise ValueError("Invalid " + key)
        return value
    def integer(key, low, high):
        value = numeric(key, low, high)
        if type(value) is not int:
            raise ValueError("Integer required for " + key)
        return value
    def boolean(key):
        if type(config.get(key)) is not bool:
            raise ValueError("Boolean required for " + key)
        return config[key]
    units = {"adc": "Adc", "percent": "Percent", "depth_cm": "DepthCm",
             "distance_cm": "DistanceCm", "dbfs": "Dbfs", "index": "Index"}
    accepted = {"humidity_unit": ("adc", "percent"), "raindrop_unit": ("adc", "percent"),
                "water_unit": ("depth_cm", "distance_cm"), "rain_sound_unit": ("dbfs", "index")}
    for key, choices in accepted.items():
        if config.get(key) not in choices:
            raise ValueError("Receiver units must be confirmed for " + key)
    stale = numeric("stale_seconds", 5, 180)
    if not 1 <= interval <= 60 or not 0.1 <= airtime <= 1 or not 0 <= jitter <= 1:
        raise ValueError("Invalid transmission interval, airtime cap, or jitter")
    if (interval + jitter) * 3 + 6.5 >= stale:
        raise ValueError("Stale budget must cover three intervals, jitter and acquisition age")
    expected = config.get("expected_interval_seconds")
    if expected is not None and (type(expected) not in (int, float) or expected != interval):
        raise ValueError("Interval must match the receiver's configured expected interval")
    profile = dict(receiverEnabled=True,
                   frequencyHz=round(numeric("frequency_mhz", 863, 928) * 1_000_000),
                   bandwidthHz=round(numeric("bandwidth_khz", 125, 500) * 1000),
                   sf=integer("spreading_factor", 5, 12), cr=integer("coding_rate", 5, 8),
                   sync=integer("sync_word", 0, 255), preamble=integer("preamble_symbols", 6, 65535),
                   crc=boolean("crc"), invertIq=boolean("invert_iq"), explicitHeader=True,
                   txDbm=integer("tx_dbm", -9, 14), staleMs=round(stale * 1000),
                   intervalMs=round(interval * 1000), jitterMs=round(jitter * 1000), airtimePercent=airtime,
                   soil=units[config["humidity_unit"]], rain=units[config["raindrop_unit"]],
                   water=units[config["water_unit"]], sound=units[config["rain_sound_unit"]])
    if profile["bandwidthHz"] not in (125000, 250000, 500000):
        raise ValueError("Unsupported bandwidth")
    if profile["water"] == "DistanceCm":
        profile.update(datum=numeric("sensor_datum_cm", 0.01, 400),
                       distanceMin=numeric("distance_min_cm", 2, 100),
                       distanceMax=numeric("distance_max_cm", 3, 400))
        if not profile["distanceMin"] < profile["distanceMax"] or profile["datum"] > profile["distanceMax"]:
            raise ValueError("Inconsistent receiver distance datum")
    if profile["sound"] == "Index":
        # Existing MARKAZ index units cannot describe the original acoustic dBFS
        # endpoints. Require a separate explicit RAQIB-only mapping definition.
        mapping = config.get("raqib_dbfs_index_mapping")
        if not isinstance(mapping, dict) or set(mapping) != {"quiet_dbfs", "strong_dbfs"}:
            raise ValueError("Index profile needs an explicit raqib_dbfs_index_mapping")
        quiet, strong = mapping["quiet_dbfs"], mapping["strong_dbfs"]
        if any(type(v) not in (int, float) or not math.isfinite(v) for v in (quiet, strong)) or not -120 <= quiet < strong <= 0:
            raise ValueError("Invalid RAQIB dBFS-to-index mapping")
        profile.update(quiet=quiet, strong=strong)
    encoded = json.dumps(profile, sort_keys=True, separators=(",", ":")).encode()
    profile["fingerprint"] = int.from_bytes(hashlib.sha256(encoded).digest()[:4], "big") or 1
    return profile


def header(profile):
    lines = ['#pragma once', '#include "markaz_telemetry.h"', 'namespace markaz_configuration {',
             'inline markaz_link::Profile profile() {', '  markaz_link::Profile p;']
    for key, value in profile.items():
        if key in ("soil", "rain", "water", "sound"):
            literal = "markaz_link::Unit::" + value
        elif type(value) is bool:
            literal = "true" if value else "false"
        else:
            literal = str(value)
        lines.append(f"  p.{key} = {literal};")
    return "\n".join(lines + ['  return p;', '}', '} // namespace markaz_configuration', ''])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="Operator-supplied active profile, read-only input")
    parser.add_argument("--interval", type=float, required=True)
    parser.add_argument("--airtime-percent", type=float, default=1.0)
    parser.add_argument("--jitter", type=float, default=0.25)
    args = parser.parse_args()
    try:
        profile = checked_profile(json.loads(args.input.read_text(encoding="utf-8-sig")),
                                  args.interval, args.airtime_percent, args.jitter)
    except (ValueError, OSError) as exc:
        parser.exit(1, str(exc) + "\n")
    OUTPUT.write_text(header(profile), encoding="utf-8")
    print(f"Wrote RAQIB profile fingerprint {profile['fingerprint']:08x}. Rebuild and confirm on the sender.")


if __name__ == "__main__":
    main()
