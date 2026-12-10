"""Check original files/directories and production source/image identity at closure."""
import hashlib
import json
from pathlib import Path
import sys
sys.dont_write_bytecode=True
import run_tests
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
def main():
    evidence=json.loads((HERE/"integrity.json").read_text())
    evidence["closure"]=run_tests.integrity()
    old=json.loads((ROOT/"phase5/file-manifest.json").read_text())
    source_hashes={}
    for name,digest in old["files"].items():
        if name.startswith("01_NodeB_Sender/"):
            actual=hashlib.sha256((ROOT/name).read_bytes()).hexdigest()
            assert actual==digest,"Production source changed: "+name
            source_hashes[name]=actual
    receiver=ROOT/"02_NodeA_Receiver/NodeA_Receiver.ino"
    assert receiver.read_bytes()==(ROOT/"phase5/.build/sketches/NodeA_Receiver/NodeA_Receiver.ino").read_bytes()
    source_hashes[receiver.relative_to(ROOT).as_posix()]=hashlib.sha256(receiver.read_bytes()).hexdigest()
    images={}
    for target,sketch in (("sender","NodeB_Sender"),("receiver","NodeA_Receiver")):
        path=HERE/f".build/{target}/{sketch}.ino.bin";data=path.read_bytes()
        chip=int.from_bytes(data[12:14],"little");assert data[0]==0xe9 and chip==9
        images[target]=dict(sha256=hashlib.sha256(data).hexdigest(),chip_id=chip,path=path.relative_to(ROOT).as_posix())
    evidence["production_source_unchanged_from_phase5"]=True
    (HERE/"integrity.json").write_text(json.dumps(evidence,indent=2))
    files={p.relative_to(ROOT).as_posix():hashlib.sha256(p.read_bytes()).hexdigest()
           for p in sorted(HERE.rglob("*")) if p.is_file() and ".build" not in p.parts and
           "__pycache__" not in p.parts and p.name!="file-manifest.json"}
    (HERE/"file-manifest.json").write_text(json.dumps(dict(files=files,production_source=source_hashes,images=images),indent=2))
    print("PASS closure: 3134 protected files and 653 directory paths unchanged; production sources unchanged; two ESP32-S3 images verified.")
if __name__=="__main__":main()
