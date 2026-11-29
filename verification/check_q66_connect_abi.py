#!/usr/bin/env python3
"""Verify q66 Connect binding fingerprints against the exact target AP image.
Requires only Python; no synthetic firmware or substituted symbol addresses.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import struct
import tomllib

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x0c0c0000

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('image', type=Path)
    parser.add_argument('--target', default='q66-4.100.188', choices=['q66-4.100.188','q66-4.100.179'])
    args = parser.parse_args()
    image = args.image.read_bytes()
    profile = ROOT / 'firmwares' / args.target
    evidence = json.loads((profile/'symbols/connect.json').read_text())
    assert hashlib.sha256(image).hexdigest() == evidence['firmware_sha256'], 'Wrong firmware image'
    abi = {k:int(v,0) for k,v in re.findall(r'#define (\w+)\s+(?:\(\(uintptr_t\))?(0x[0-9a-fA-F]+|[0-9]+)u?', (profile/'sync_abi.h').read_text())}
    # Both Connect and the database port must bind the real rename entry.
    native = (profile/'firmware.h').read_text()
    rename = re.search(r'#define FW_RENAME UINT32_C\((0x[0-9a-fA-F]+)\)', native)
    assert int(rename[1], 0) == abi['FW_RENAME']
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
        if witness['meaning'] == 'SAR MTU offset':
            assert expected[:2] == b'\xb5\xf8', 'Expected native ldrh.w from connection r5'
            assert struct.unpack_from('<H', expected, 2)[0] & 0xfff == abi['L2_MTU_OFFSET'], 'Native SAR MTU offset differs from port'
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
    native_count = witness_count = 0
    if (profile/'symbols/native.json').exists():
        native_evidence=json.loads((profile/'symbols/native.json').read_text())
        assert native_evidence['firmware_sha256'] == hashlib.sha256(image).hexdigest()
        native_count = len(native_evidence['functions'])
        witness_count = len(native_evidence['witnesses'])
        for key,record in native_evidence['functions'].items():
            binding=re.search(r'#define '+key+r' UINT32_C\((0x[0-9a-fA-F]+)\)',native)
            assert int(binding[1],0)==int(record['callable'],0),key
            off=int(record['entry'],0)-BASE
            assert image[off:off+32].hex()==record['entry_32_bytes'],key
        for key,value in native_evidence['globals'].items():
            binding=re.search(r'#define '+key+r' UINT32_C\((0x[0-9a-fA-F]+)\)',native)
            assert int(binding[1],0)==int(value,0),key
        for w in native_evidence['witnesses']:
            off=int(w['address'],0)-BASE;expected=bytes.fromhex(w['bytes'])
            assert image[off:off+len(expected)]==expected,w['meaning']
    loader_path = profile/'symbols/loader.json'
    if loader_path.exists():
        loader = json.loads(loader_path.read_text())
        config = tomllib.loads((profile/'profile.toml').read_text())
        assert loader['firmware_sha256'] == config['firmware_sha256'] == hashlib.sha256(image).hexdigest()
        for key,record in loader['functions'].items():
            assert config['loader'][key] == int(record['address'],0),key
            off=int(record['entry'],0)-BASE
            assert image[off:off+32].hex()==record['entry_32_bytes'],key
        for key,value in loader['globals'].items():
            assert config['loader'][key] == int(value,0),key
        for key,value in loader['identity'].items():
            assert config['loader'][key] == int(value,0),key
            off=int(value,0)-BASE
            expected=config['firmware_version' if key=='fw_version_addr' else 'firmware_build'].encode()
            assert image[off:off+len(expected)]==expected,key
        native_count += len(loader['functions'])
    print(f"PASS {args.target} ABI: {len(evidence['functions'])+len(calendar['functions'])+native_count} entries, {len(evidence['witnesses'])+len(calendar['witnesses'])+witness_count} instruction witnesses, exact image SHA256")

if __name__ == '__main__':
    main()
