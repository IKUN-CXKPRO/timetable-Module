#!/usr/bin/env python3
"""Verify q66 Connect binding fingerprints against the exact .188 AP image.
Requires only Python; no synthetic firmware or substituted symbol addresses.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import struct

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x0c0c0000

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('image', type=Path)
    image = parser.parse_args().image.read_bytes()
    profile = ROOT / 'firmwares/q66-4.100.188'
    evidence = json.loads((profile/'symbols/connect.json').read_text())
    assert hashlib.sha256(image).hexdigest() == evidence['firmware_sha256'], 'Wrong firmware image'
    abi = {k:int(v,0) for k,v in re.findall(r'#define (\w+)\s+(?:\(\(uintptr_t\))?(0x[0-9a-fA-F]+|[0-9]+)u?', (profile/'sync_abi.h').read_text())}
    # Both Connect and the database port must bind the real rename entry.
    native = (profile/'firmware.h').read_text()
    rename = re.search(r'#define FW_RENAME UINT32_C\((0x[0-9a-fA-F]+)\)', native)
    assert int(rename[1], 0) == abi['FW_RENAME'] == 0x0c33d7dd
    for key,record in evidence['functions'].items():
        assert abi[key] == int(record['callable'],0), key
        offset = int(record['entry'],0)-BASE
        assert image[offset:offset+32].hex() == record['entry_32_bytes'], key
    for key,value in evidence['globals'].items():
        assert abi[key] == int(value,0), key
    for key,value in evidence['abi'].items():
        assert abi[key] == value, key
    for address,value in evidence['literals'].items():
        assert struct.unpack_from('<I',image,int(address,0)-BASE)[0] == int(value,0), address
    for witness in evidence['witnesses']:
        offset = int(witness['address'],0)-BASE
        expected = bytes.fromhex(witness['bytes'])
        assert image[offset:offset+len(expected)] == expected, witness['meaning']
    calendar = json.loads((profile/'symbols/calendar.json').read_text())
    cal_abi = {k:int(v,0) for k,v in re.findall(r'#define (CAL_\w+) UINT32_C\((0x[0-9a-fA-F]+)\)', (profile/'calendar_abi.h').read_text())}
    assert hashlib.sha256(image).hexdigest() == calendar['firmware_sha256']
    for key,record in calendar['functions'].items():
        assert cal_abi[key] == int(record['callable'],0), key
        offset = int(record['entry'],0)-BASE
        assert image[offset:offset+32].hex() == record['entry_32_bytes'], key
    for key,value in calendar['globals'].items():
        assert cal_abi[key] == int(value,0), key
    for address,value in calendar['literals'].items():
        assert struct.unpack_from('<I',image,int(address,0)-BASE)[0] == int(value,0), address
    for witness in calendar['witnesses']:
        offset = int(witness['address'],0)-BASE
        expected = bytes.fromhex(witness['bytes'])
        assert image[offset:offset+len(expected)] == expected, witness['meaning']
    print(f"PASS q66 .188 Connect/calendar ABI: {len(evidence['functions'])+len(calendar['functions'])} entries, {len(evidence['witnesses'])+len(calendar['witnesses'])} instruction witnesses, exact image SHA256")

if __name__ == '__main__':
    main()
