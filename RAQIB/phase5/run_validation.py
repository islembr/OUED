"""No flashing or radio operations. All outputs stay in RAQIB. References read-only."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import zipfile

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[1]
WORKSPACE = ROOT.parents[1]
BUILD = ROOT / "phase5/.build"
CXX = Path("C:/Users/LENOVO/.platformio/packages/toolchain-gccmingw32/bin/g++.exe")
PYTHON = sys.executable
NODE = "C:/Users/LENOVO/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/bin/node.exe"

def integrity():
    baseline = json.loads((ROOT / "phase1/baseline_hashes.json").read_text(encoding="utf-8-sig"))
    expected = {row["path"].replace("\\", "/"): row["sha256"].lower() for row in baseline
                if row["path"].replace("\\", "/").startswith("sentine-master/")}
    actual = {str(p.relative_to(WORKSPACE)).replace("\\", "/"): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in (WORKSPACE / "sentine-master").rglob("*") if p.is_file()}
    missing=sorted(expected.keys()-actual.keys()); added=sorted(actual.keys()-expected.keys())
    modified=sorted(k for k in expected.keys() & actual.keys() if expected[k]!=actual[k])
    zip_mismatches=[]
    with zipfile.ZipFile(WORKSPACE / "sentine-master.zip") as archive:
        archived={"sentine-master/"+i.filename: hashlib.sha256(archive.read(i)).hexdigest()
                  for i in archive.infolist() if not i.is_dir()}
        zip_mismatches=sorted(set(expected)^set(archived)) + sorted(k for k in expected.keys() & archived.keys() if expected[k]!=archived[k])
    result=dict(protected_count=len(expected),actual_count=len(actual),missing=missing,added=added,modified=modified,
                original_zip_mismatches=zip_mismatches,pass_integrity=not(missing or added or modified or zip_mismatches))
    assert len(expected)==3134 and result["pass_integrity"], result
    return result

def main():
    BUILD.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy();env["PATH"]=str(CXX.parent)+os.pathsep+env.get("PATH","")
    env["PYTHONDONTWRITEBYTECODE"]="1"
    commands=[]
    def run(args):
        result=subprocess.run(list(map(str,args)),env=env,cwd=ROOT,text=True,capture_output=True)
        commands.append(dict(command=list(map(str,args)),returncode=result.returncode,output=result.stdout+result.stderr))
        print(result.stdout+result.stderr,flush=True)
        (ROOT/"phase5/test-results.json").write_text(json.dumps(commands,indent=2),encoding="utf-8")
        result.check_returncode()
    before=integrity()
    include=ROOT/"01_NodeB_Sender/NodeB_Sender"
    for phase,source in ((2,"analog_sensor_test"),(3,"acoustic_test"),(4,"scheduling_test"),(5,"compatibility_test")):
        args=[CXX,"-std=c++14" if phase==5 else "-std=c++11","-Wall","-Wextra","-Werror","-I",include]
        if phase==5:
            args += ["-I",WORKSPACE/"sentine-master/sentine-master/firmware/include","-I",
                     WORKSPACE/"sentine-master/sentine-master/firmware/.pio/libdeps/markaz/ArduinoJson/src"]
        exe=BUILD/(source+".exe")
        run(args+[ROOT/f"phase{phase}/tests/{source}.cpp","-o",exe]);run([exe])
    exe=BUILD/"modes_test.exe"
    run([CXX,"-std=c++11","-Wall","-Wextra","-Werror","-I",ROOT/"phase5/tests/stubs","-I",include,
         ROOT/"phase5/tests/modes_test.cpp","-o",exe]);run([exe])
    run([PYTHON,ROOT/"phase1/tests/run_tests.py","--cxx",CXX])
    for phase,name in ((2,"test_analog_dashboard.py"),(3,"test_dashboard.py"),(5,"test_profile.py")):
        run([PYTHON,ROOT/f"phase{phase}/tests/{name}"])
    for phase in (1,2,3):run([NODE,ROOT/f"phase{phase}/tests/dashboard_test.js"])
    after=integrity()
    (ROOT/"phase5/integrity.json").write_text(json.dumps(dict(before_tests=before,after_tests=after),indent=2),encoding="utf-8")
    print("PASS all Phase 1-5 tests; original 3134-file hash and ZIP inventories unchanged")

if __name__=="__main__":main()
