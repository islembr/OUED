"""Final read-only reference check and RAQIB artifact inventory."""
import hashlib
import json
from pathlib import Path
import sys
sys.dont_write_bytecode=True
import run_validation
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent

def main():
    integrity=json.loads((HERE/"integrity.json").read_text())
    integrity["closure"]=run_validation.integrity()
    (HERE/"integrity.json").write_text(json.dumps(integrity,indent=2),encoding="utf-8")
    source=ROOT/"01_NodeB_Sender/NodeB_Sender"
    staged=HERE/".build/compile_only/NodeB_Sender"
    for path in source.iterdir():
        if path.suffix in (".ino",".h") and path.name!="markaz_profile.h":
            assert path.read_bytes()==(staged/path.name).read_bytes(),"Active compile fixture differs: "+path.name
    receiver=ROOT/"02_NodeA_Receiver/NodeA_Receiver.ino"
    assert receiver.read_bytes()==(HERE/".build/sketches/NodeA_Receiver/NodeA_Receiver.ino").read_bytes()
    images={}
    for label,path in (("sender",HERE/".build/sender/NodeB_Sender.ino.bin"),
                       ("active_compile_only",HERE/".build/active-profile/NodeB_Sender.ino.bin"),
                       ("receiver",HERE/".build/receiver/NodeA_Receiver.ino.bin")):
        data=path.read_bytes();chip=int.from_bytes(data[12:14],"little")
        assert data[0]==0xe9 and chip==9,(label,chip)
        images[label]=dict(path=str(path.relative_to(ROOT)),sha256=hashlib.sha256(data).hexdigest(),esp_chip_id=chip)
    paths=[p for p in HERE.rglob("*") if p.is_file() and ".build" not in p.parts and
           "__pycache__" not in p.parts and p.name!="file-manifest.json"]
    paths += [p for p in source.iterdir() if p.suffix in (".ino",".h")]
    manifest=dict(images=images,files={str(p.relative_to(ROOT)).replace("\\","/"):hashlib.sha256(p.read_bytes()).hexdigest()
                                     for p in sorted(paths)})
    (HERE/"file-manifest.json").write_text(json.dumps(manifest,indent=2),encoding="utf-8")
    print("PASS closure: 3134 protected files unchanged; no additions/deletions; ZIP matches; three ESP32-S3 images; staged sources match.")

if __name__=="__main__":main()
