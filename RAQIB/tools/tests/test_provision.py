import importlib.util
from pathlib import Path
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[2]
spec=importlib.util.spec_from_file_location('provision',ROOT/'tools/provision_keys.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
class ProvisionTests(unittest.TestCase):
    def test_matched_private_pair_and_no_overwrite(self):
        build=ROOT/'release/.build';build.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            root=Path(directory)
            for leaf in ('01_NodeB_Sender/NodeB_Sender','02_NodeA_Receiver'):(root/leaf).mkdir(parents=True)
            first,second=module.provision(root)
            before=first.read_bytes();self.assertEqual(before,second.read_bytes())
            self.assertEqual(before.count(b'0x'),32)
            with self.assertRaises(FileExistsError):module.provision(root)
            self.assertEqual(before,first.read_bytes());self.assertEqual(before,second.read_bytes())
    def test_missing_layout_refused(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaises(FileNotFoundError):module.provision(Path(directory))
if __name__=='__main__':unittest.main(verbosity=2)
