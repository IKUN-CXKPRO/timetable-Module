#!/usr/bin/env python3
"""Execute production registration and exact q66 register_driver instructions.

Only inode allocation/locking and module status callbacks are seams. Checks
that the fops pointer and zero private data reach the native inode correctly.
Requires a completed target build, pyelftools and Unicorn; no physical claim.
"""
from pathlib import Path
import argparse, hashlib, re, shutil, struct, subprocess, tempfile, tomllib
from elftools.elf.elffile import ELFFile
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
ROOT = Path(__file__).resolve().parents[1]
SEAMS = '''
#include "firmware.h"
struct fw_file_operations g_tt_fops;
unsigned probe_resets, probe_phase;
int probe_result;
void tt_status_reset(void){probe_resets++;}
void tt_status_set(int result,unsigned phase){probe_result=result;probe_phase=phase;}
unsigned tt_registered_app_id(void){return 0;}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--target', default='q66-4.100.188', choices=['q66-4.100.188', 'q66-4.100.179'])
    args = parser.parse_args()
    fw = ROOT/'firmwares'/args.target
    image = args.image.read_bytes()
    assert hashlib.sha256(image).hexdigest() == tomllib.loads((fw/'profile.toml').read_text())['firmware_sha256']
    entry = int(re.search(r'#define FW_REGISTER_DRIVER UINT32_C\((0x[0-9a-fA-F]+)\)', (fw/'firmware.h').read_text())[1], 0)
    m = Machine(image, initialize_data=False)
    with tempfile.TemporaryDirectory(prefix='q66-entry-') as tmp:
        tmp = Path(tmp); source = tmp/'seams.c'; source.write_text(SEAMS)
        subprocess.run(['clang', '--target=arm-none-eabi', '-mcpu=cortex-m33', '-mthumb',
            '-mfloat-abi=soft', '-ffreestanding', '-Os', '-I'+str(fw),
            '-c', str(source), '-o', str(tmp/'seams.o')], check=True)
        elf = tmp/'probe.elf'
        subprocess.run([shutil.which('ld.lld') or '/opt/homebrew/bin/ld.lld',
            '-Ttext=0x10000000', '--gc-sections', '--entry=module_main',
            str(next((ROOT/'build'/args.target/'module').glob('*-entry.o'))),
            str(tmp/'seams.o'), '-o', str(elf)], check=True)
        with elf.open('rb') as f:
            e = ELFFile(f); pages = set()
            for s in e.iter_segments():
                if s['p_type'] == 'PT_LOAD':
                    pages.update(range(s['p_vaddr']&~4095, (s['p_vaddr']+s['p_memsz']+4095)&~4095, 4096))
            for page in pages: m.u.mem_map(page, 4096)
            for s in e.iter_segments():
                if s['p_type'] == 'PT_LOAD' and s['p_filesz']: m.u.mem_write(s['p_vaddr'], s.data())
            syms = {s.name:s['st_value'] for s in e.get_section_by_name('.symtab').iter_symbols() if s.name}
    def word(p): return struct.unpack('<I', m.u.mem_read(p, 4))[0]
    inode = 0x20070000; allocations = []; fail = [False]
    def reserve(u):
        p = u.reg_read(UC_ARM_REG_R0)
        assert bytes(m.u.mem_read(p, 15)) == b'/dev/timetable\0'
        allocations.append(p)
        if fail[0]: return 0xfffffffb
        m.put(u.reg_read(UC_ARM_REG_R1), inode)
        return 0
    locks = (0xc332cd4, 0xc332ce4) if args.target.endswith('.179') else (0xc332d74, 0xc332d84)
    for a in locks: m.hooks[a] = lambda u: 0
    m.hooks[0xc913278 if args.target.endswith('.179') else 0xc91dd68] = reserve
    assert m.call(syms['module_main']) == 0
    assert word(inode+16) == syms['g_tt_fops'] and word(inode+24) == 0
    assert word(syms['probe_result']) == 0 and word(syms['probe_resets']) == 1
    m.call(syms['module_main']); assert len(allocations) == 1, 'duplicate constructor registration'
    m.u.mem_write(syms['s_ctor_done'], b'\0'); fail[0] = True
    m.call(syms['module_main'])
    assert word(syms['probe_result']) == 0xffffffff
    assert word(inode+16) == syms['g_tt_fops'] and word(inode+24) == 0
    print(f'PASS {args.target}: production entry + native register_driver, three-argument ABI, fops/private-data inode fields, idempotence and failure')


if __name__ == '__main__': main()
