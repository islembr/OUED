import copy
import importlib.util
import json
from pathlib import Path
import sys
import os
import unittest
sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("configure_profile", ROOT / "phase5/configure_profile.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
REFERENCE = Path(os.environ.get("OUED_WORKSPACE", ROOT.parents[1])) / "sentine-master/sentine-master/config/example.json"


class ProfileTests(unittest.TestCase):
    def fixture(self):
        c = json.loads(REFERENCE.read_text(encoding="utf-8-sig")) if REFERENCE.exists() else dict(
            version=3, board="heltec_wifi_lora_32_V3", bandwidth_khz=125, spreading_factor=7,
            coding_rate=5, sync_word=18, preamble_symbols=8, crc=True, invert_iq=False, tx_dbm=5)
        c.update(test_mode=False, radio_confirmed=True, frequency_mhz=868,
                 humidity_unit="percent", raindrop_unit="percent", water_unit="depth_cm", rain_sound_unit="dbfs",
                 stale_seconds=180, expected_interval_seconds=40)
        return c

    def test_reference_refused_without_writing(self):
        if not REFERENCE.exists():
            self.skipTest("Original receiver example not distributed; set OUED_WORKSPACE")
        before = module.OUTPUT.read_bytes()
        with self.assertRaises(ValueError):
            module.checked_profile(json.loads(REFERENCE.read_text(encoding="utf-8-sig")), 40, 1, .25)
        self.assertEqual(before, module.OUTPUT.read_bytes())

    def test_whitelist_and_stable_fingerprint(self):
        c = self.fixture()
        c["secret_test_marker"] = "MUST_NOT_COPY"
        p = module.checked_profile(c, 40, 1, .25)
        self.assertEqual(p["frequencyHz"], 868000000)
        self.assertNotIn("MUST_NOT_COPY", module.header(p))
        self.assertEqual(p, module.checked_profile(c, 40, 1, .25))

    def test_invalid_profiles(self):
        for key, value in (("frequency_mhz",433), ("radio_confirmed",False), ("bandwidth_khz",200),
                           ("humidity_unit","unknown"), ("water_unit","percent"), ("crc",1),
                           ("spreading_factor",True), ("stale_seconds",90), ("tx_dbm",22),
                           ("expected_interval_seconds",30)):
            with self.subTest(key=key):
                c = self.fixture(); c[key] = value
                with self.assertRaises(ValueError): module.checked_profile(c,40,1,.25)

    def test_distance_and_index(self):
        c = self.fixture(); c.update(water_unit="distance_cm",sensor_datum_cm=100,
                                    distance_min_cm=2,distance_max_cm=400,rain_sound_unit="index")
        with self.assertRaises(ValueError): module.checked_profile(c,40,1,.25)
        c["raqib_dbfs_index_mapping"] = dict(quiet_dbfs=-80,strong_dbfs=-20)
        self.assertEqual(module.checked_profile(c,40,1,.25)["datum"],100)
        c["raqib_dbfs_index_mapping"]["strong_dbfs"]=-100
        with self.assertRaises(ValueError): module.checked_profile(c,40,1,.25)

if __name__ == "__main__": unittest.main(verbosity=2)
