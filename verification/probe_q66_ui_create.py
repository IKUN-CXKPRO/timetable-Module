#!/usr/bin/env python3
"""Regression for q66 crash28/29/30: stale r1 used as a style-list pointer.

Executes the exact AP's one/two argument object creation and initialization
instructions, plus the production tt_ui_content_create ARM object. Allocation,
class construction, dirty marking and later styling are explicit seams. This
is an ABI/crash probe, not real LVGL layout or display validation.
"""
from pathlib import Path
import argparse, hashlib, re, shutil, struct, subprocess, tempfile
from elftools.elf.elffile import ELFFile
from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_INVALID, UcError
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
ROOT=Path(__file__).resolve().parents[1]
EXPECTED='d8c517e3e9a7414876492e940e3e9d5b19de35619ceace1c079e3e097499e325'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image',type=Path);args=parser.parse_args()
    image=args.image.read_bytes()
    assert hashlib.sha256(image).hexdigest()==EXPECTED,'Wrong exact firmware'
    header=(ROOT/'firmwares/q66-4.100.188/firmware.h').read_text()
    entry=int(re.search(r'#define FW_LV_OBJ_CREATE UINT32_C\((0x[0-9a-fA-F]+)\)',header)[1],0)
    assert entry==0xc385e59,'Use the single-argument wrapper'
    # Exact native wrapper: push; r1=0; frame; bl two-argument factory; pop.
    assert image[0xc385e58-0xc0c0000:0xc385e64-0xc0c0000].hex()=='80b5002100affff7ebff80bd'
    m=Machine(image,initialize_data=False)
    objects=ROOT/'build/q66-4.100.188/module'
    with tempfile.TemporaryDirectory(prefix='q66-ui-create-')as tmp:
        elf=Path(tmp)/'probe.elf'
        subprocess.run([shutil.which('ld.lld')or'/opt/homebrew/bin/ld.lld',
            '-Ttext=0x10000000','--gc-sections','--entry=tt_ui_content_create',
            str(next(objects.glob('*-ui.o'))),str(next(objects.glob('*-aeabi_mem.o'))),
            '-o',str(elf)],check=True)
        with elf.open('rb')as f:
            e=ELFFile(f);pages=set()
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD':pages.update(range(s['p_vaddr']&~4095,(s['p_vaddr']+s['p_memsz']+4095)&~4095,4096))
            for page in pages:m.u.mem_map(page,4096)
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD'and s['p_filesz']:m.u.mem_write(s['p_vaddr'],s.data())
            symbols={s.name:s['st_value']for s in e.get_section_by_name('.symtab').iter_symbols()if s.name}
    obj,parent=0x20080000,0x20081000
    allocations=[];factory_args=[];faults=[];styling=[];fail_alloc=[False]
    def allocate(u):
        allocations.append(u.reg_read(UC_ARM_REG_R1))
        m.u.mem_write(obj,bytes(128));return 0 if fail_alloc[0]else obj
    def observe(u,a,n,d):
        if a==0xc385e38:factory_args.append(u.reg_read(UC_ARM_REG_R1))
    def invalid(u,access,address,size,value,data):
        faults.append((u.reg_read(UC_ARM_REG_PC),address));return False
    m.u.hook_add(UC_HOOK_CODE,observe)
    m.u.hook_add(UC_HOOK_MEM_INVALID,invalid)
    m.hooks[0xc380e48]=allocate
    m.hooks[0xc381156]=lambda u:0 # dirty marking, not the crashing style read
    m.hooks[0xc37ffb4]=lambda u:0 # class constructor after the style read
    for key in ['FW_LV_OBJECT_REMOVE_STYLES','FW_LV_OBJECT_PAD_TOP','FW_LV_OBJECT_PAD_BOTTOM','FW_LV_OBJ_SET_SCROLLBAR_MODE']:
        a=int(re.search(r'#define '+key+r' UINT32_C\((0x[0-9a-fA-F]+)\)',header)[1],0)&~1
        m.hooks[a]=lambda u:styling.append(u.reg_read(UC_ARM_REG_R0))or 0
    def call(a,root=parent,stale=0x27):
        for r,v in [(UC_ARM_REG_R0,root),(UC_ARM_REG_R1,stale),(UC_ARM_REG_R2,1),(UC_ARM_REG_R3,0x20082cc2)]:m.u.reg_write(r,v)
        m.u.reg_write(UC_ARM_REG_SP,0x20060000);m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
        m.u.emu_start(a|1,RETURN,count=10000)
        assert m.u.reg_read(UC_ARM_REG_PC)==RETURN,'Instruction budget'
        return m.u.reg_read(UC_ARM_REG_R0)
    try:
        call(0xc385e39)
        raise AssertionError('Old two-argument entry did not reproduce crash')
    except UcError:
        assert faults[-1]==(0xc385dbc,0x27),faults
    print('PASS reproduced exact crash PC 0x0c385dbc, BFAR 0x27 with old binding')
    before=len(faults)
    for stale in [0x27,1,0xffffffff,0xc8ac2dd,0x20081000]:
        assert call(symbols['tt_ui_content_create'],stale=stale)==obj
        assert factory_args[-1]==0 and allocations[-1]==parent
    assert len(faults)==before and len(styling)==20
    fail_alloc[0]=True
    assert call(symbols['tt_ui_content_create'])==0
    assert call(symbols['tt_ui_content_create'],root=0)==0
    assert len(styling)==20,'Failed/null creation must not style a missing object'
    print('PASS production content creation: native wrapper clears stale r1, correct parent, null/allocation failure, no invalid reads')


if __name__=='__main__':main()
