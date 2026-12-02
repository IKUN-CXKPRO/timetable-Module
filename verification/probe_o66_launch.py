#!/usr/bin/env python3
"""O66 first/repeated home opening with production ARM code and native wrappers.

Requires the built target, Unicorn and pyelftools. GUI class construction,
layout, font engine and mounted VFS are explicit seams, not a display model.
Native object factory, mkdir/statfs and module code execute.
"""
import argparse
from collections import deque
import hashlib
import json
from pathlib import Path
import shutil
import re
import struct
import subprocess
import tempfile
import tomllib

from elftools.elf.elffile import ELFFile
from unicorn import UC_HOOK_CODE, UcError
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
from o66_addresses import address_map

ROOT = Path(__file__).resolve().parents[1]
BASE = 0x0c0a0000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--target', default='o66-3.1.33', choices=['o66-3.1.33','o66-3.1.28'])
    args = parser.parse_args()
    native_addr = address_map(args.target)
    fw = ROOT/'firmwares'/args.target
    image = args.image.read_bytes()
    profile = tomllib.loads((fw/'profile.toml').read_text())
    assert hashlib.sha256(image).hexdigest() == profile['firmware_sha256']
    evidence=json.loads((fw/'symbols/launch.json').read_text())
    assert evidence['firmware_sha256']==profile['firmware_sha256']
    header=(fw/'firmware.h').read_text()
    for name,record in evidence['functions'].items():
        actual=int(re.search(r'#define '+name+r' UINT32_C\((0x[\da-fA-F]+)\)',header).group(1),16)
        assert actual==int(record['callable'],16),name
        off=(actual&~1)-BASE
        assert image[off:off+32].hex()==record['entry_32_bytes'],name
    for record in evidence['witnesses']:
        off=int(record['address'],16)-BASE;expected=bytes.fromhex(record['bytes'])
        assert image[off:off+len(expected)]==expected,record['meaning']
    m = Machine(image, False, flash=BASE, cpu=UC_CPU_ARM_CORTEX_M33)
    source, dest, end = struct.unpack_from('<3I', image, 0x70)
    m.u.mem_write(dest, image[source-(BASE+0x20000000):source-(BASE+0x20000000)+end-dest])
    objects = [p for p in (ROOT/'build'/args.target/'module').glob('*.o')
               if not p.name.endswith('-unqlite.o')]
    with tempfile.TemporaryDirectory(prefix='tt-o66-launch-') as temp:
        elf = Path(temp)/'launch.elf'
        subprocess.run([shutil.which('ld.lld') or '/opt/homebrew/bin/ld.lld',
            '-Ttext=0x10000000', '--gc-sections', '--entry=tt_home_on_create',
            '--undefined=tt_ui_content_create', '--undefined=tt_ui_label_cn',
            '--undefined=tt_register_driver', '--undefined=tt_ui_stop_timers',
            '--undefined=tt_about_on_create',
            *map(str, objects), '-o', str(elf)], check=True)
        with elf.open('rb') as stream:
            e = ELFFile(stream)
            pages = set()
            for s in e.iter_segments():
                if s['p_type'] == 'PT_LOAD':
                    pages.update(range(s['p_vaddr'] & ~4095,
                        (s['p_vaddr']+s['p_memsz']+4095) & ~4095, 4096))
            for page in pages: m.u.mem_map(page, 4096)
            for s in e.iter_segments():
                if s['p_type'] == 'PT_LOAD' and s['p_filesz']:
                    m.u.mem_write(s['p_vaddr'], s.data())
            syms = {s.name:s['st_value'] for s in e.get_section_by_name('.symtab').iter_symbols() if s.name}

    def reg(u, n): return u.reg_read([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3][n])
    def word(p): return struct.unpack('<I', m.u.mem_read(p,4))[0]
    def cstr(p):
        result = bytearray()
        while m.u.mem_read(p+len(result),1)[0]:
            result += m.u.mem_read(p+len(result),1)
            assert len(result)<65536
        return result.decode()
    trace = deque(maxlen=16)
    m.u.hook_add(UC_HOOK_CODE, lambda u,a,n,d:trace.append(a))
    def call(name, *args, expected_fault=False):
        address = syms[name] if isinstance(name,str) else name
        for r,v in zip([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3],(*args,0,0,0,0)):
            m.u.reg_write(r,v)
        m.u.reg_write(UC_ARM_REG_SP,0x20060000)
        m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
        try: m.u.emu_start(address|1,RETURN,count=3000000)
        except Exception:
            if not expected_fault: print('ARM trace:',[hex(p)for p in trace])
            raise
        assert m.u.reg_read(UC_ARM_REG_PC)==RETURN, name
        return m.u.reg_read(UC_ARM_REG_R0)

    heap = 0x20100000
    objects_by_ptr = {}
    def alloc(size,kind='object'):
        nonlocal heap
        p=heap; heap+=(size+7)&~7
        assert heap<0x201f0000
        m.u.mem_write(p,bytes(size)); objects_by_ptr[p]=kind
        return p
    style_calls=[];event_bindings=[];rows=[];font_calls=[];directions=[];cleared=[]
    def obj_new(u):
        p=alloc(192)
        m.put(p,reg(u,0));m.put(p+4,reg(u,1))
        return p
    def obj_init(u):
        assert reg(u,1)==0, 'object factory leaked uninitialized r1 into native init-flags pointer'
        return 0
    def style(u):
        assert reg(u,0) in objects_by_ptr
        style_calls.append(tuple(reg(u,i)for i in range(4)));return 0
    def event(u):
        assert reg(u,0) in objects_by_ptr
        event_bindings.append(tuple(reg(u,i)for i in range(4)));return 1
    def content(u):
        p=reg(u,0);assert objects_by_ptr[p]=='object'
        primary=alloc(128,'primary');secondary=alloc(128,'secondary')
        accessory=alloc(128,'accessory');badge=alloc(128,'badge')
        m.put(p+0x5c,primary,secondary)
        m.put(p+0x74,accessory,badge)
        rows.append((p,cstr(reg(u,2)),cstr(reg(u,3)) if reg(u,3) else ''))
        return p
    def font(u):
        assert cstr(reg(u,0))=='MiSans-Regular'
        font_calls.append((reg(u,1),reg(u,2)))
        return alloc(32,'font')
    def set_size(u):
        assert reg(u,0) in objects_by_ptr
        return 0
    m.hooks.update({native_addr(0xc26a360):obj_new,native_addr(0xc26c614):obj_init,
        native_addr(0xc2320b6):lambda u:0,native_addr(0xc26cee4):lambda u:0,native_addr(0xc26cd10):lambda u:0,
        native_addr(0xc4fa844):lambda u:alloc(128,'title'),native_addr(0xc37ad1c):content,
        native_addr(0xc26cc76):set_size,native_addr(0xc26c9d8):style,native_addr(0xc268964):event,
        native_addr(0xc26cbc0):lambda u:0,native_addr(0xc26d3fc):lambda u:0,native_addr(0xc26c02e):lambda u:0,
        native_addr(0xc3159fc):font,native_addr(0xc26ceb8):lambda u:0,
        native_addr(0xc268598):lambda u:directions.append((reg(u,0),reg(u,1))) or 0,
        native_addr(0xc261020):lambda u:cleared.append((reg(u,0),reg(u,1))) or 0,
        native_addr(0xc30901c):lambda u:alloc(128,'label'),native_addr(0xc30c730):lambda u:0,
        native_addr(0xc26d960):lambda u:0,native_addr(0xc2da1e0):lambda u:alloc(32,'timer'),
        native_addr(0xc2d9df0):lambda u:0})
    # Real mkdir dispatch reaches the mount's +0x54 operation. A statfs call with
    # mode 0755 as its output buffer instead fails in native memset at 0x1ed.
    files={};fds={};directories={'/'};created=[]
    tcb=0x20070000;inode=0x20071000;ops=0x20072000
    m.u.mem_write(inode+14,struct.pack('<H',3));m.put(inode+16,ops)
    m.put(ops+0x54,0x20017001)
    def find(u):
        p=reg(u,0);m.put(p+4,inode);m.put(p+16,word(p));m.put(p+20,0)
        return 0
    def mkdir(u):
        assert reg(u,0)==inode and reg(u,2)==0o755
        path=cstr(reg(u,1));directories.add(path);created.append(path);return 0
    def memset(u):
        m.u.mem_write(reg(u,0),bytes([reg(u,1)&255])*reg(u,2));return reg(u,0)
    def openf(u):
        path=cstr(reg(u,0));flags=reg(u,1)
        if path not in files:
            if not flags&4:return 0xffffffff
            assert path.rsplit('/',1)[0] in directories
            files[path]=b''
        fd=max([2,*fds])+1;fds[fd]=[path,0];return fd
    def readf(u):
        path,at=fds[reg(u,0)];data=files[path][at:at+reg(u,2)]
        fds[reg(u,0)][1]+=len(data)
        if data:m.u.mem_write(reg(u,1),data)
        return len(data)
    def writef(u):
        path,at=fds[reg(u,0)];data=bytes(m.u.mem_read(reg(u,1),reg(u,2)))
        files[path]=files[path][:at]+data;fds[reg(u,0)][1]+=len(data);return len(data)
    def close(u):del fds[reg(u,0)];return 0
    def clock(u):m.u.mem_write(reg(u,1),struct.pack('<qii',1796083200,0,0));return 0
    m.hooks.update({native_addr(0xc11ecc8):lambda u:tcb,native_addr(0xc511100):find,
        0x20017000:mkdir,native_addr(0xc390f44):lambda u:0,native_addr(0xc4e10a8):memset,
        native_addr(0xc39547c):openf,native_addr(0xc3955dc):readf,native_addr(0xc395ac6):writef,native_addr(0xc394d10):close,
        native_addr(0xc0ea200):clock})
    root=alloc(192)
    try:
        call(native_addr(0xc260edc),root,0xdeadbeef,expected_fault=True)
        raise AssertionError('old one-arg factory binding was unexpectedly safe')
    except AssertionError as err:
        assert 'uninitialized r1' in str(err),err
    call('tt_ui_content_create',root,0xdeadbeef)
    # The wrong statfs binding is retained only as a regression witness.
    path=alloc(64);m.u.mem_write(path,b'/data/timetable\0')
    try:
        call(native_addr(0xc3959f4),path,0o755,expected_fault=True)
        raise AssertionError('old mkdir->statfs call did not reproduce invalid write')
    except UcError:
        pass
    assert call('tt_home_on_create',0,root,0)==0
    assert '/data/timetable/courses.json' in files and '/data/timetable' in created
    assert any('点击下天' in row[2] for row in rows)
    initial=len(rows)
    assert call('tt_home_on_resume',0)==0 and len(rows)>initial
    assert not fds
    assert any(prop==0x1d and value==0 for _,prop,value,_ in style_calls)
    assert any(direction==0xc for _,direction in directions)
    for p,_,_ in rows:
        assert (p,0) in directions and (p,0x130) in cleared
    assert any(objects_by_ptr[p]=='secondary' and flags==0x130 for p,flags in cleared)
    assert all(objects_by_ptr[p] not in ('accessory','badge') for p,_,_,_ in event_bindings)
    assert any(objects_by_ptr[p]=='secondary' for p,_,_,_ in event_bindings)
    # This firmware has no runtime property getter and its filesystem build
    # properties may contain only display values. Read the actual ROM line.
    files['/etc/build.prop']=b'ro.product.device.width=212\n'
    assert call('tt_about_on_create',0,root,0)==0
    assert next(value for _,title,value in reversed(rows) if title=='运行固件')==profile['firmware_version']
    assert not fds
    text=alloc(64);m.u.mem_write(text,'课程详情'.encode()+b'\0')
    assert call('tt_ui_label_cn',root,text,18)!=0
    assert font_calls==[(18,0),(22,0),(32,0)],font_calls
    assert all(not 0x2010cd00<=p<0x2010d400 for _,_,p,_ in style_calls)
    # Driver registration also uses the target's native three-argument ABI.
    driver_inode=alloc(40,'inode')
    def reserve(u):m.put(reg(u,1),driver_inode);return 0
    m.hooks.update({native_addr(0xc390e10):lambda u:0,native_addr(0xc390b2c):lambda u:0,native_addr(0xc529218):reserve})
    call('tt_register_driver')
    assert word(driver_inode+16)!=0 and word(driver_inode+24)==0
    assert struct.unpack('<H',m.u.mem_read(driver_inode+14,2))[0]&15==1
    print('PASS old mkdir->statfs reproduces invalid 0755 write; fixed native mkdir creates first-launch JSON directory')
    print('PASS production first/repeated home creation; native one-arg object wrapper supplies zero init flags')
    print('PASS native title/subtitle child offsets and managed Chinese font creation; no cross-device style-table read')
    print('PASS about page reads exact ROM firmware version without a property getter or filesystem version key')
    print('PASS native three-argument driver registration, inode fops +16 and private +24')
    print('GUI layout/font rendering and mounted VFS are seams; this is not a Mirage or physical-device display test.')


if __name__=='__main__':main()
