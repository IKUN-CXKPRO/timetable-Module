#!/usr/bin/env python3
"""Check N67 exact-image bindings and critical native structure witnesses."""
from pathlib import Path
import argparse,hashlib,json,re,struct,tomllib
ROOT=Path(__file__).resolve().parents[1]
BASE=0xc080000

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('image',type=Path);args=parser.parse_args()
    image=args.image.read_bytes();fw=ROOT/'firmwares/n67-3.1.190'
    profile=tomllib.loads((fw/'profile.toml').read_text())
    assert hashlib.sha256(image).hexdigest()==profile['firmware_sha256'],'Wrong exact AP'
    def macros(name):
        return {k:int(v,0)for k,v in re.findall(r'#define (\w+)\s+(?:UINT32_C\(|\(\(uintptr_t\))?(0x[0-9a-fA-F]+|\d+)',(fw/name).read_text())}
    entries=witnesses=0
    for name,header in [('native','firmware.h'),('connect','sync_abi.h'),('calendar','calendar_abi.h')]:
        data=json.loads((fw/'symbols'/f'{name}.json').read_text());bindings=macros(header)
        assert data['firmware_sha256']==profile['firmware_sha256']
        for key,record in data['functions'].items():
            assert bindings[key]==int(record['callable'],0),key
            off=int(record['entry'],0)-BASE
            assert image[off:off+32].hex()==record['entry_32_bytes'],key
            entries+=1
        for key,value in data.get('globals',{}).items():assert bindings[key]==int(value,0),key
        for key,value in data.get('abi',{}).items():assert bindings[key]==value,key
        for w in data['witnesses']:
            off=int(w['address'],0)-BASE;expected=bytes.fromhex(w['bytes'])
            assert image[off:off+len(expected)]==expected,w['meaning'];witnesses+=1
    sync=macros('sync_abi.h')
    assert sync['L2_RX_BUFFERED']==0 and sync['TIMER_SIZE']==88
    assert image[0xc54bdb6-BASE:0xc54bdba-BASE]==b'\xb4\xf8\x4a\x30'
    assert sync['L2_MTU_OFFSET']==0x4a and sync['FW_STAT_SIZE_OFFSET']==24
    # Startup DATA copy initializes the native calendar list's payload stride.
    # The list is 48 bytes; protobuf items remain 28 bytes inside it.
    data_src, data_dst, data_end = struct.unpack_from('<3I', image, 0x70)
    data_alias = 0x2c080000
    list_off = data_src - data_alias + (0x200a1e98 - data_dst)
    assert struct.unpack_from('<I', image, list_off)[0] == 48
    version_offset=profile['loader']['version_address']-BASE
    assert image[version_offset:version_offset+len(profile['firmware_version'])+1] == profile['firmware_version'].encode()+b'\0'
    for key,value in macros('canopus_band9_loader_config.h').items():
        if key.startswith('CANOPUS_FW_'):
            assert value&1 and BASE<value<BASE+len(image),key
    assert (ROOT/'devices/n67/display.toml').read_bytes()==(ROOT/'devices/10pro/display.toml').read_bytes()
    assert profile['presentation_device']=='10pro'
    print(f'PASS N67 exact SHA256, {entries} function fingerprints, {witnesses} native witnesses, MTU/stat/app/page ABI, version address and 10 Pro geometry')

if __name__=='__main__':main()
