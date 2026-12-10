import ast
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "03_PC_Dashboard/dashboard.py"


class AnalogDashboard(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Load the production normalizer without starting the serial application.
        fn = next(node for node in ast.parse(APP.read_text()).body
                  if isinstance(node, ast.FunctionDef) and node.name == "normalize_analog")
        namespace = {}
        exec(compile(ast.Module(body=[fn], type_ignores=[]), str(APP), "exec"), namespace)
        cls.normalize = staticmethod(namespace["normalize_analog"])

    def test_channel_flags_independent_and_valid_zero(self):
        raw = dict(sens_flags=1, rain_raw=3900, rain_pct=0, soil_raw=1200, soil_pct=0)
        stats = self.normalize(raw)
        self.assertEqual((stats["rain_valid"], stats["rain_pct"]), (1, 0))
        self.assertEqual((stats["soil_valid"], stats["soil_pct"], stats["soil_raw"]), (0, None, 1200))
        stats = self.normalize(dict(sens_flags=2, soil_raw=1850, soil_pct=75))
        self.assertEqual((stats["soil_valid"], stats["soil_pct"], stats["rain_pct"]), (1, 75, None))

    def test_bad_raw_percent_and_flags(self):
        for raw, pct, flags in [(65535, 0, 3), (4096, 0, 3), (2000, 65535, 3), (2000, -1, 3),
                                (2000, 101, 3), (2000, True, 3), (2000, 0, -1), (2000, 0, None)]:
            with self.subTest(raw=raw, pct=pct, flags=flags):
                stats = self.normalize(dict(sens_flags=flags, rain_raw=raw, rain_pct=pct))
                self.assertEqual((stats["rain_valid"], stats["rain_pct"]), (0, None))

    def test_stale_preserves_only_diagnostics(self):
        stats = self.normalize(dict(sens_flags=3, rain_raw=3900, rain_pct=0, soil_raw=1200, soil_pct=100), fresh=False)
        self.assertEqual((stats["rain_pct"], stats["soil_pct"]), (None, None))
        self.assertEqual((stats["rain_valid"], stats["soil_valid"]), (0, 0))
        self.assertEqual((stats["rain_raw"], stats["soil_raw"]), (3900, 1200))


if __name__ == "__main__":
    unittest.main(verbosity=2)
