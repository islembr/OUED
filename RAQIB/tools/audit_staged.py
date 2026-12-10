"""Inspect actual Git index blobs without printing credentials or key material.

python RAQIB/tools/audit_staged.py --repo . --private-source ORIGINAL_LOCAL_RAQIB
The optional local source augments generic checks with known private key matches.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import subprocess

def git(repo,*args):return subprocess.check_output(['git','-C',str(repo),*args])
def audit(repo,private=None):
    known=set()
    if private:
        candidates=list(private.glob('KEYS*.txt'))+list((private/'04_Archive_Older_Sketches').glob('*.ino'))
        candidates+=list((private/'01_NodeB_Sender').rglob('secrets.local.h'))+list((private/'02_NodeA_Receiver').glob('secrets.local.h'))
        for path in candidates:
            text=path.read_text(errors='ignore')
            for array in re.findall(r'(?:0x[0-9a-fA-F]{2}[\s,]*){16,}',text):
                value=bytes.fromhex(''.join(re.findall(r'0x([0-9a-fA-F]{2})',array)))
                if len(value)>=16 and len(set(value))>3:known.add(value)
            for value in re.findall(r'(?<![0-9a-fA-F])[0-9a-fA-F]{64}(?![0-9a-fA-F])',text):
                if len(set(value))>3:known.add(bytes.fromhex(value))
    failures=[];files=[]
    for entry in git(repo,'ls-files','--stage','-z').split(b'\0'):
        if not entry:continue
        meta,name=entry.split(b'\t',1);mode,oid,stage=meta.decode().split();name=name.decode()
        if stage!='0' or mode=='160000':failures.append((name,'Unmerged index or embedded repository'))
        data=git(repo,'cat-file','blob',oid);text=data.decode('utf-8',errors='replace')
        path=Path(name)
        if any(p in {'.git','.build','.pio','.venv','venv','node_modules','__pycache__','sentine-master','.local'} for p in path.parts):
            failures.append((name,'Forbidden directory'))
        if 'secrets.local' in name or 'PRIVATE_DO_NOT_SHARE' in name or path.suffix.lower() in {'.bin','.elf','.exe','.o','.a','.rar','.zip','.sqlite','.pyc','.tmp','.bak'}:
            failures.append((name,'Private/build/archive artifact'))
        if len(data)>1024*1024:failures.append((name,'Exceeds 1 MiB review limit'))
        if b'\0' in data:failures.append((name,'Unexpected binary data'))
        for pattern,label in ((r'-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----','Private key'),
                              (r'\bgh[pousr]_[A-Za-z0-9]{20,}\b|\bgithub_pat_[A-Za-z0-9_]{30,}\b','GitHub token'),
                              (r'\bAKIA[0-9A-Z]{16}\b','AWS access key'),
                              (r'https?://[^\s/:]+:[^\s/@]+@','Embedded URL credentials')):
            if re.search(pattern,text):failures.append((name,label))
        if path.suffix=='.ino' and re.search(r'\bPSK\s*\[\s*32\s*\]\s*=\s*\{',text):
            failures.append((name,'Hardcoded sketch PSK'))
        lower=text.lower()
        arrays=[bytes.fromhex(''.join(re.findall(r'0x([0-9a-fA-F]{2})',v)))
                for v in re.findall(r'(?:0x[0-9a-fA-F]{2}[\s,]*){16,}',text)]
        for value in known:
            if value in data or value.hex() in lower or base64.b64encode(value).decode() in text or any(value in a for a in arrays):
                failures.append((name,'Known local private material matched'));break
        files.append(dict(path=name,bytes=len(data),sha256=hashlib.sha256(data).hexdigest()))
    assert files,'Nothing staged'
    return dict(passed=not failures,files=len(files),total_bytes=sum(f['bytes'] for f in files),
                largest_bytes=max(f['bytes'] for f in files),known_private_values_checked=len(known),
                failures=failures,inventory=files,
                review='Actual Git index blobs; pattern and known-value audit, not a guarantee against every unknown secret format')
def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--repo',type=Path,required=True)
    parser.add_argument('--private-source',type=Path);parser.add_argument('--report',type=Path)
    args=parser.parse_args();result=audit(args.repo,args.private_source)
    if args.report:args.report.write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps({k:v for k,v in result.items() if k!='inventory'},indent=2))
    if not result['passed']:raise SystemExit(1)
if __name__=='__main__':main()
