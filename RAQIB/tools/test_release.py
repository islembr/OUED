"""Run portable regressions; optionally include the original read-only MARKAZ tree.

python tools/test_release.py --cxx g++ --node node --reference-workspace D:/OUED
Without the reference workspace, reference-dependent checks are explicitly skipped.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parents[1]

def reference_integrity(workspace):
    import zipfile
    baseline=json.loads((ROOT/'phase1/baseline_hashes.json').read_text(encoding='utf-8-sig'))
    expected={r['path'].replace('\\','/'):r['sha256'].lower() for r in baseline if r['path'].replace('\\','/').startswith('sentine-master/')}
    actual={p.relative_to(workspace).as_posix():hashlib.sha256(p.read_bytes()).hexdigest()
            for p in (workspace/'sentine-master').rglob('*') if p.is_file()}
    assert actual==expected and len(actual)==3134,'Protected path or SHA-256 mismatch'
    with zipfile.ZipFile(workspace/'sentine-master.zip') as archive:
        archived={'sentine-master/'+i.filename:hashlib.sha256(archive.read(i)).hexdigest() for i in archive.infolist() if not i.is_dir()}
        directories={'sentine-master'}
        for i in archive.infolist():
            p=Path('sentine-master')/i.filename
            if i.is_dir():directories.add(p.as_posix().rstrip('/'))
            directories.update(v.as_posix() for v in p.parents if v.as_posix()!='.')
    assert archived==expected,'Original ZIP mismatch'
    actual_dirs={'sentine-master'}|{p.relative_to(workspace).as_posix() for p in (workspace/'sentine-master').rglob('*') if p.is_dir()}
    assert actual_dirs==directories and len(actual_dirs)==653,'Protected directory mismatch'
    return dict(files=3134,directories=653,added=0,deleted=0,modified=0,original_zip_match=True)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cxx',default=os.environ.get('CXX','g++'))
    parser.add_argument('--node',default='node')
    parser.add_argument('--reference-workspace',type=Path)
    args=parser.parse_args()
    compiler=Path(shutil.which(args.cxx) or args.cxx).resolve()
    node=shutil.which(args.node) or args.node
    build=ROOT/'release/.build/tests';build.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy();env['PYTHONDONTWRITEBYTECODE']='1';env['PATH']=str(compiler.parent)+os.pathsep+env.get('PATH','')
    evidence=dict(steps=[],skipped=[])
    ref=None
    if args.reference_workspace:
        workspace=args.reference_workspace.resolve();evidence['protected_before']=reference_integrity(workspace)
        env['OUED_WORKSPACE']=str(workspace);ref=workspace/'sentine-master/sentine-master'
    else:
        evidence['skipped'].append('Original protected files/ZIP, actual MARKAZ parser/engine/alert integration: reference workspace not supplied')
    def run(command):
        result=subprocess.run(list(map(str,command)),cwd=ROOT,env=env,capture_output=True,text=True)
        evidence['steps'].append(dict(command=list(map(str,command)),returncode=result.returncode,output=result.stdout+result.stderr))
        (ROOT/'release/test-results.json').write_text(json.dumps(evidence,indent=2),encoding='utf-8')
        print(result.stdout+result.stderr,flush=True);result.check_returncode()
    include=['-I',ROOT/'01_NodeB_Sender/NodeB_Sender']
    native=[(2,'analog_sensor_test'),(3,'acoustic_test'),(4,'scheduling_test'),(5,'modes_test')]
    if ref:native.extend([(5,'compatibility_test'),(6,'end_to_end')])
    for phase,name in native:
        command=[compiler,'-std=c++14' if name in ('compatibility_test','end_to_end') else '-std=c++11','-Wall','-Wextra','-Werror']+include
        if name=='modes_test':command+=['-I',ROOT/'phase5/tests/stubs']
        if name in ('compatibility_test','end_to_end'):
            command+=['-I',ref/'firmware/include','-I',ref/'firmware/.pio/libdeps/markaz/ArduinoJson/src']
        if name=='end_to_end':
            source=(ref/'firmware/src/main.cpp').read_text();start=source.index('void sendHaris(){');end=source.index('void updateSnapshot()',start)
            (build/'send_haris.inc').write_text(source[start:end])
            command+=['-I',ROOT/'phase6/tests','-I',build]
        exe=build/(name+('.exe' if os.name=='nt' else ''))
        command+=[ROOT/f'phase{phase}/tests/{name}.cpp','-o',exe]
        if name=='end_to_end':
            if os.name!='nt':
                evidence['skipped'].append('Phase6 CNG HMAC backend requires Windows; other reference parser/engine tests still run')
                continue
            command+=['-lbcrypt']
        run(command);run([exe])
    run([sys.executable,ROOT/'phase1/tests/run_tests.py','--cxx',compiler])
    for name in ('phase2/tests/test_analog_dashboard.py','phase3/tests/test_dashboard.py','phase5/tests/test_profile.py','tools/tests/test_provision.py'):
        run([sys.executable,'-B',ROOT/name])
    for phase in (1,2,3):run([node,ROOT/f'phase{phase}/tests/dashboard_test.js'])
    if ref:evidence['protected_after']=reference_integrity(workspace)
    evidence['passed']=True
    (ROOT/'release/test-results.json').write_text(json.dumps(evidence,indent=2),encoding='utf-8')
    print('PASS release regressions; skipped optional layers: '+str(len(evidence['skipped'])))
if __name__=='__main__':main()
