import ast
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
DASHBOARD = ROOT / "03_PC_Dashboard/dashboard.py"
definition = next(node for node in ast.parse(DASHBOARD.read_text()).body
                  if isinstance(node, ast.FunctionDef) and node.name == "normalize_acoustic")
scope = {}
exec(compile(ast.Module(body=[definition], type_ignores=[]), str(DASHBOARD), "exec"), scope)
normalize = scope["normalize_acoustic"]


class AcousticTelemetry(unittest.TestCase):
    def test_valid_floor_and_zero_peak(self):
        self.assertEqual(normalize({"mic_valid": 1, "mic_db": -120.0, "mic_peak": 0}),
                         {"mic_valid": 1, "mic_db": -120.0, "mic_peak": 0})
        self.assertEqual(normalize({"mic_db": -51.2, "mic_peak": 20})["mic_valid"], 1)

    def test_rejects_invalid_fields_and_disconnected_telemetry(self):
        for stats in ({}, {"mic_db": -3276.8, "mic_peak": 65535},
                      {"mic_valid": 0, "mic_db": -19, "mic_peak": 12},
                      {"mic_db": float("nan"), "mic_peak": 1},
                      {"mic_db": 1, "mic_peak": 1}, {"mic_db": -20, "mic_peak": 105}):
            self.assertEqual(normalize(stats), {"mic_valid": 0, "mic_db": None, "mic_peak": None})
        self.assertEqual(normalize({"mic_db": -12.3, "mic_peak": 41}, fresh=False),
                         {"mic_valid": 0, "mic_db": None, "mic_peak": None})


if __name__ == "__main__":
    unittest.main(verbosity=2)
