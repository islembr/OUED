"""Offline-only regression and pipeline tests. Never execute protected build scripts."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import zipfile
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
WS=ROOT.parents[1]
REF=WS/"sentine-master/sentine-master"
spec=importlib.util.spec_from_file_location("phase5_validation",ROOT/"phase5/run_validation.py")
previous=importlib.util.module_from_spec(spec);spec.loader.exec_module(previous)

def integrity():
    result=previous.integrity()
    with zipfile.ZipFile(WS/"sentine-master.zip") as archive:
        expected={"sentine-master"}
        for info in archive.infolist():
            relative=Path("sentine-master")/info.filename
            if info.is_dir():expected.add(relative.as_posix().rstrip("/"))
            expected.update(p.as_posix() for p in relative.parents if p.as_posix()!=".")
    actual={p.relative_to(WS).as_posix() for p in (WS/"sentine-master").rglob("*") if p.is_dir()}
    actual.add("sentine-master")
    result["directories"]=dict(expected=len(expected),actual=len(actual),added=sorted(actual-expected),missing=sorted(expected-actual))
    assert actual==expected,result["directories"]
    return result

def main():
    build=HERE/".build/tests";build.mkdir(parents=True,exist_ok=True)
    evidence=json.loads((HERE/"integrity.json").read_text())
    evidence["before_tests"]=integrity()
    (HERE/"integrity.json").write_text(json.dumps(evidence,indent=2))
    # Extract the exact function, preserving all policy and scheduling branches.
    main_source=(REF/"firmware/src/main.cpp").read_text()
    start=main_source.index("void sendHaris(){");end=main_source.index("void updateSnapshot()",start)
    function=main_source[start:end]
    (build/"send_haris.inc").write_text(function)
    (HERE/"extracted-code.json").write_text(json.dumps(dict(source="sentine-master/sentine-master/firmware/src/main.cpp",
        function="sendHaris",sha256=hashlib.sha256(function.encode()).hexdigest(),modified=False),indent=2))
    env=os.environ.copy();env["PATH"]=str(previous.CXX.parent)+os.pathsep+env.get("PATH","")
    env["PYTHONDONTWRITEBYTECODE"]="1"
    records=[]
    def run(args):
        result=subprocess.run(list(map(str,args)),cwd=ROOT,env=env,text=True,capture_output=True)
        records.append(dict(command=list(map(str,args)),returncode=result.returncode,output=result.stdout+result.stderr))
        (HERE/"test-results.json").write_text(json.dumps(records,indent=2))
        print(result.stdout+result.stderr,flush=True);result.check_returncode()
    includes=["-I",ROOT/"01_NodeB_Sender/NodeB_Sender"]
    reference=["-I",REF/"firmware/include","-I",REF/"firmware/.pio/libdeps/markaz/ArduinoJson/src"]
    for phase,name in ((2,"analog_sensor_test"),(3,"acoustic_test"),(4,"scheduling_test"),(5,"compatibility_test"),(5,"modes_test"),(6,"end_to_end")):
        args=[previous.CXX,"-std=c++14" if name in ("compatibility_test","end_to_end") else "-std=c++11","-Wall","-Wextra","-Werror"]+includes
        if name in ("compatibility_test","end_to_end"):args+=reference
        if name=="modes_test":args+=["-I",ROOT/"phase5/tests/stubs"]
        if name=="end_to_end":args+=["-I",HERE/"tests","-I",build]
        exe=build/(name+".exe")
        args += [ROOT/f"phase{phase}/tests/{name}.cpp","-o",exe]
        if name=="end_to_end":args += ["-lbcrypt"]
        run(args);run([exe])
    run([sys.executable,ROOT/"phase1/tests/run_tests.py","--cxx",previous.CXX])
    for phase,name in ((2,"test_analog_dashboard.py"),(3,"test_dashboard.py"),(5,"test_profile.py")):
        run([sys.executable,ROOT/f"phase{phase}/tests/{name}"])
    for phase in (1,2,3):run([previous.NODE,ROOT/f"phase{phase}/tests/dashboard_test.js"])
    evidence["after_tests"]=integrity()
    (HERE/"integrity.json").write_text(json.dumps(evidence,indent=2))
    print("PASS all Phase 1-6 tests, actual MARKAZ pipeline/alerts and protected file/directory inventories")

if __name__=="__main__":main()
