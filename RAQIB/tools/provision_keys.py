"""Generate an independent local 32-byte PSK for the matched RAQIB secure pair.

Never prints key bytes. Existing headers are never overwritten. Share a pair's
headers only through a private provisioning channel, never through GitHub.
"""
from pathlib import Path
import secrets

ROOT=Path(__file__).resolve().parents[1]
def provision(root=ROOT):
    destinations=[root/'01_NodeB_Sender/NodeB_Sender/secrets.local.h',root/'02_NodeA_Receiver/secrets.local.h']
    if any(path.exists() for path in destinations):
        raise FileExistsError('Existing local key configuration found; no files overwritten. Preserve the matched pair.')
    if not all(path.parent.is_dir() for path in destinations):
        raise FileNotFoundError('Run inside a complete RAQIB checkout')
    key=secrets.token_bytes(32)
    text='#pragma once\n#include <stdint.h>\n// PRIVATE: never commit; same key on the matched secure pair.\n'
    text+='static const uint8_t PSK[32] = {'+', '.join('0x'+format(byte,'02x') for byte in key)+'};\n'
    for path in destinations:
        with path.open('x',encoding='utf-8') as output:output.write(text)
    return destinations
def main():
    try:provision()
    except (OSError,ValueError) as error:raise SystemExit(str(error))
    print('Provisioned two private matching headers. No key bytes printed. Do not commit these files.')
if __name__=='__main__':main()
