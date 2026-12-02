#!/usr/bin/env python3
"""Check O66 production ABI fingerprints and native layout witnesses against AP."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import tomllib

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x0c0a0000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--target', default='o66-3.1.28', choices=['o66-3.1.28'])
    parser.add_argument('image', type=Path)
    args = parser.parse_args()
    fw = ROOT/'firmwares'/args.target
    data = args.image.read_bytes()
    profile = tomllib.loads((fw/'profile.toml').read_text())
    assert hashlib.sha256(data).hexdigest() == profile['firmware_sha256']
    count = 0
    for name, header in [('native', 'firmware.h'), ('connect', 'sync_abi.h'),
                         ('calendar', 'calendar_abi.h')]:
        evidence = json.loads((fw/'symbols'/f'{name}.json').read_text())
        assert evidence['firmware_sha256'] == profile['firmware_sha256']
        macros = {k: int(v, 16) for k, v in re.findall(
            r'#define (\w+) (?:UINT32_C\(|\(\(uintptr_t\))?(0x[\da-fA-F]+)',
            (fw/header).read_text())}
        for key, record in evidence['symbols'].items():
            address = int(record['value'], 16)
            assert macros[key] == address, key
            if 'entry_32_bytes' in record:
                off = (address&~1)-BASE
                assert data[off:off+32].hex() == record['entry_32_bytes'], key
                count += 1
        for witness in evidence['witnesses']:
            off = int(witness['address'], 16)-BASE
            expected = bytes.fromhex(witness['bytes'])
            assert data[off:off+len(expected)] == expected, witness['meaning']
        if name == 'calendar':
            src, dst, end = struct.unpack_from('<3I', data, 0x70)
            address = macros['CAL_LIST']
            off = src-(BASE+0x20000000)+address-dst
            assert dst <= address < end
            assert data[off:off+12] == struct.pack('<3I', 48, 0, 0)
    p = profile['loader']
    assert data[p['fw_version_addr']-BASE:].startswith(b'3.1.28\n')
    assert data[p['fw_build_addr']-BASE:].startswith(profile['firmware_build'].encode()+b'\n')
    assert (ROOT/'devices/o66/display.toml').read_bytes() == (ROOT/'devices/q66/display.toml').read_bytes()
    assert profile['presentation_device'] == 'q66'
    print(f'PASS {args.target}: exact AP hash, {count} function fingerprints, native witnesses, version/build strings, calendar list48 and shared O66/Q66 layout')


if __name__ == '__main__': main()
