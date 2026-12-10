"""Run real portable C++ logic, sender command simulation and Python checks.
Usage: python phase1/tests/run_tests.py --cxx /path/to/g++
Requires a native GCC-compatible C++11 compiler; no boards or serial ports used.
"""
import argparse
import ast
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
WORKSPACE = Path(os.environ.get("OUED_WORKSPACE", ROOT.parents[1]))
SENDER = ROOT / "01_NodeB_Sender/NodeB_Sender/NodeB_Sender.ino"
INCLUDE = SENDER.parent


class Compatibility(unittest.TestCase):
    def test_crypto_and_radio_unchanged(self):
        records = json.loads((ROOT / "phase1/invariants.json").read_text())
        for path, expected in records.items():
            s = (ROOT / path.replace("\\", "/")).read_text()
            start = s.index("// ---- Security v2:")
            end = s.index("// -------------------- Statistics", start)
            self.assertEqual(hashlib.sha256(s[start:end].encode()).hexdigest(),
                             expected.get("provisioned_crypto_sha256", expected["crypto_sha256"]))
            self.assertEqual(re.findall(r"^#define RF_.*$", s, re.M), expected["radio_defines"])
            radio = s[s.index("bool initRadio()"):s.index("void setup()")]
            self.assertEqual(hashlib.sha256(radio.encode()).hexdigest(), expected["radio_init_sha256"])

    def test_workspace_scope(self):
        if not (WORKSPACE / "sentine-master").is_dir():
            self.skipTest("Protected references not distributed; set OUED_WORKSPACE for original SHA-256 checks")
        for record in json.loads((ROOT / "phase1/baseline_hashes.json").read_text(encoding="utf-8-sig")):
            if not record["path"].replace("\\", "/").startswith("sentine-master/"):
                continue
            f = WORKSPACE / Path(record["path"].replace("\\", "/"))
            self.assertTrue(f.is_file(), str(f))
            self.assertEqual(hashlib.sha256(f.read_bytes()).hexdigest().upper(), record["sha256"], str(f))

    def test_wire_layout(self):
        s = SENDER.read_text()
        r = (ROOT / "02_NodeA_Receiver/NodeA_Receiver.ino").read_text()
        self.assertIn("uint8_t plain[56]", s)
        self.assertIn("uint8_t ping[81]", s)
        self.assertIn("uint8_t pong[33]", r)
        for offset in (4, 6, 8, 10, 12, 16, 20, 24, 26, 30, 34, 38, 42, 44, 46, 48, 52, 54):
            self.assertRegex(s, rf"putU(?:16|32)LE\(plain \+ {offset},")
            self.assertRegex(r, rf"get[UI](?:16|32)LE\(plain \+ {offset}\)")
        self.assertIn("plain[28] = usStatus", s)
        self.assertIn("plain[29] = usValid ? 1 : 0", s)
        self.assertIn("plain[51] = 0", s)
        self.assertIn("usValid ? (int32_t)lroundf(usWaterDepthCm * 10) : -1", s)
        self.assertNotIn('getFloat("usbase"', s)
        self.assertNotIn('putFloat("usbase"', s)

    def test_sender_gpio_assignments(self):
        s = SENDER.read_text()
        for name, pin in {"DIO1_PIN": 14, "BUTTON_PIN": 0, "US_TRIG_PIN": 4,
                          "US_ECHO_PIN": 5, "RAIN_AO_PIN": 2, "SOIL_AO_PIN": 3}.items():
            self.assertRegex(s, rf"#define {name}\s+{pin}\b")
        self.assertIn("acoustic_runtime::begin()", s)
        mic = (ROOT / "01_NodeB_Sender/NodeB_Sender/acoustic_runtime.h").read_text()
        for signal, pin in (("bclk", 6), ("ws", 7), ("din", 41)):
            self.assertIn(f"config.gpio_cfg.{signal} = GPIO_NUM_{pin};", mic)
        self.assertIn("Wire.begin(17, 18)", s)
        self.assertIn("digitalWrite(36, LOW)", s)


class Dashboard(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (ROOT / "03_PC_Dashboard/dashboard.py").read_text()
        tree = ast.parse(cls.source)
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "normalize_water")
        ns = {}
        exec(compile(ast.Module(body=[fn], type_ignores=[]), "dashboard.py", "exec"), ns)
        cls.normalize = staticmethod(ns["normalize_water"])

    def test_fault_depth_is_null_raw_preserved(self):
        for status in (0, 1, 4, 5, 6, 99):
            kv = self.normalize(dict(us_status=status, us_valid=1, us_depth_cm=0, us_dist_cm=450, us_echo_us=26190))
            self.assertEqual(kv["us_valid"], 0)
            self.assertIsNone(kv["us_depth_cm"])
            self.assertEqual(kv["us_dist_cm"], 450)

    def test_valid_zero_and_water(self):
        for status, depth in ((2, 0), (3, 20)):
            kv = self.normalize(dict(us_status=status, us_valid=1, us_depth_cm=depth, us_echo_us=5820))
            self.assertEqual(kv["us_valid"], 1)
            self.assertEqual(kv["us_depth_cm"], depth)

    def test_invalid_and_missing_payload(self):
        for depth in (-0.1, None, float("nan"), float("inf"), 401):
            kv = self.normalize(dict(us_status=3, us_valid=1, us_depth_cm=depth))
            self.assertIsNone(kv["us_depth_cm"])
            self.assertIsNone(kv["us_dist_cm"])
        self.assertIsNone(self.normalize({})["us_depth_cm"])

    def test_stale_telemetry_is_invalid(self):
        kv = self.normalize(dict(us_status=2, us_valid=1, us_depth_cm=0), fresh=False)
        self.assertEqual(kv["us_valid"], 0)
        self.assertIsNone(kv["us_depth_cm"])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cxx", default=os.environ.get("CXX", "g++"))
    args = parser.parse_args()
    compiler = shutil.which(args.cxx) or args.cxx
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).resolve().parent) + os.pathsep + env.get("PATH", "")
    with tempfile.TemporaryDirectory(prefix="raqib-tests-", dir=ROOT / "phase1") as temp:
        temp = Path(temp)
        sender = SENDER.read_text()
        commands = sender[sender.index("static water::Acquisition waterLevel;"):sender.index("static uint64_t cumRttSumMs")]
        harness = (ROOT / "phase1/tests/calibration_harness.cpp").read_text()
        (temp / "calibration.cpp").write_text(harness.replace("// RUNNER_INSERT_SENDER_FUNCTIONS", commands))
        for source in (ROOT / "phase1/tests/water_level_test.cpp", temp / "calibration.cpp"):
            exe = temp / (source.stem + (".exe" if os.name == "nt" else ""))
            subprocess.run([compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror", "-I", str(INCLUDE), str(source), "-o", str(exe)], env=env, check=True)
            subprocess.run([str(exe)], env=env, check=True)
    result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__]))
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main())
