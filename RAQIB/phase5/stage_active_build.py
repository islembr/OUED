"""Stage a synthetic ACTIVE profile for compilation only. Never flash this fixture."""
from pathlib import Path
import importlib.util
import shutil
import sys
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
spec=importlib.util.spec_from_file_location("profile_tests",HERE/"tests/test_profile.py")
test=importlib.util.module_from_spec(spec);spec.loader.exec_module(test)
config=test.ProfileTests().fixture()
profile=test.module.checked_profile(config,40,1,.25)
target=HERE/".build/compile_only/NodeB_Sender"
target.mkdir(parents=True,exist_ok=True)
source=ROOT/"01_NodeB_Sender/NodeB_Sender"
for path in source.iterdir():
    if path.suffix in (".ino",".h"): shutil.copy2(path,target/path.name)
(target/"markaz_profile.h").write_text(test.module.header(profile),encoding="utf-8")
(target.parent/"COMPILE_ONLY_DO_NOT_FLASH.txt").write_text(
    "Synthetic active receiver profile; not an authorized deployment profile. Never flash this fixture.\n",encoding="utf-8")
print("Staged synthetic active-profile compile fixture inside RAQIB; production header remains locked.")
