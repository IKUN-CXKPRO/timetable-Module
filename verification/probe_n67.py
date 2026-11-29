#!/usr/bin/env python3
"""N67 stages -> real module ctor -> native driver/app registration probe.
VFS, heaps, cache, inode allocation, registry map and UI delivery are seams.
The staged loader, ARM relocations, module, exact registration instructions
and exact native app install/lookup execute. No physical-device claim.
"""
from pathlib import Path
from elftools.elf.elffile import ELFFile
from collections import deque
from unicorn import UC_HOOK_CODE
import argparse, hashlib, struct, tomllib
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
ROOT=Path(__file__).resolve().parents[1]

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('image',type=Path);a=p.parse_args()
    fw=ROOT/'firmwares/n67-3.1.190';profile=tomllib.loads((fw/'profile.toml').read_text());image=a.image.read_bytes()
    assert hashlib.sha256(image).hexdigest()==profile['firmware_sha256']
    m=Machine(image,False,flash=0xc080000,cpu=UC_CPU_ARM_CORTEX_M33)
    m.u.mem_map(0x3c000000,0x800000);m.u.mem_map(0xe000e000,4096)
    stages=ROOT/'build/n67-3.1.190/stages';module=(ROOT/'dist/n67-3.1.190/timetable.elf').read_bytes()
    files={'/data/timetable/stage2.bin':(stages/'stage2.bin').read_bytes(),'/data/timetable/timetable.elf':module}
    opened={};allocations={};cursor={'kernel':0x20100000,'user':0x3c200000}
    inode=0x20072000;reserved=[];cache=[];notifications=[]
    def word(p):return struct.unpack('<I',m.u.mem_read(p,4))[0]
    def reg(u,n):return u.reg_read([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3][n])
    def string(p):
        b=bytearray()
        while m.u.mem_read(p+len(b),1)[0]:
            b.append(m.u.mem_read(p+len(b),1)[0]);assert len(b)<1024
        return bytes(b)
    def allocate(kind,n,alignment=8):
        p=(cursor[kind]+alignment-1)&~(alignment-1);cursor[kind]=p+n
        assert cursor[kind]<(0x20180000 if kind=='kernel' else 0x3c800000)
        allocations[p]=(kind,n);m.u.mem_write(p,bytes(n));return p
    def free(u):
        p=reg(u,0)
        if p:assert p in allocations;del allocations[p]
        return 0
    def openf(u):
        name=string(reg(u,0)).decode()
        if name=='/dev/timetable':return 99 if reserved else 0xffffffff
        assert name in files,name
        fd=len(opened)+3;opened[fd]=[files[name],0];return fd
    def readf(u):
        raw,pos=opened[reg(u,0)];b=raw[pos:pos+min(reg(u,2),4093)]
        opened[reg(u,0)][1]+=len(b)
        if b:m.u.mem_write(reg(u,1),b)
        return len(b)
    def reserve(u):
        assert string(reg(u,0))==b'/dev/timetable'
        reserved.append(reg(u,0));m.put(reg(u,1),inode);return 0
    def memset(u):
        p,v,n=reg(u,0),reg(u,1),reg(u,2)
        if n:m.u.mem_write(p,bytes([v&255])*n)
        return p
    def duplicate(u):
        raw=string(reg(u,0))+b'\0';p=allocate('user',len(raw));m.u.mem_write(p,raw);return p
    m.hooks.update({0xc0f11f4:lambda u:allocate('kernel',reg(u,0)),0xc0f07a4:free,
        0xc0f0e7c:lambda u:allocate('user',reg(u,1),reg(u,0)),0xc0f1170:lambda u:allocate('user',reg(u,0)),
        0xc0f0790:free,0xc37e30c:openf,0xc37dba4:lambda u:0,0xc37f458:readf,
        0xc378378:lambda u:0,0xc379cf0:lambda u:0,0xc4f032c:reserve,
        0xc52c8e0:lambda u:cache.append(reg(u,0)) or 0})
    trace=deque(maxlen=100)
    def call(addr,*args,budget=60000000):
        for r,v in zip([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3],(*args,0,0,0,0)):m.u.reg_write(r,v)
        m.u.reg_write(UC_ARM_REG_SP,0x20060000);m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
        try:m.u.emu_start(addr|1,RETURN,count=budget)
        except Exception:
            print('PC',hex(m.u.reg_read(UC_ARM_REG_PC)),'LR',hex(m.u.reg_read(UC_ARM_REG_LR)))
            print('Trace:',','.join(hex(pc)for pc in trace));raise
        assert m.u.reg_read(UC_ARM_REG_PC)==RETURN,'instruction budget'
        return m.u.reg_read(UC_ARM_REG_R0)
    entry,mailbox=0x3c010100,0x3c010f00
    m.u.mem_write(entry,(stages/'stage1.bin').read_bytes());m.put(0x200e4918,1<<7)
    assert call(entry,mailbox)==0 and word(mailbox)==0 and len(reserved)==1
    assert word(inode+28)==0 and word(inode+16)!=0
    assert not any(kind=='kernel'for kind,n in allocations.values())
    assert len(allocations)==1,'stage input/scratch leaked'
    assert cache==[1,0,1,0]
    resident=next(iter(allocations))
    with (ROOT/'dist/n67-3.1.190/timetable.elf').open('rb') as f:
        elf=ELFFile(f)
        symbols={s.name:s['st_value']for s in elf.get_section_by_name('.symtab').iter_symbols()if s.name and s['st_shndx']==1}
    def function(name):return resident+symbols[name]
    fops=word(inode+16);read,write=word(fops+8),word(fops+12)
    print('PASS stage1 -> stage2 -> relocated production ctor -> native character driver, private data +28, temporary allocations freed')
    sentinel,initializer=0x20074000,0x20075000
    m.put(0x200a1dd0,sentinel);m.put(sentinel,sentinel,sentinel)
    m.put(0x200a1d3c+12,initializer|1);m.put(0x200b0d44,0x20076000)
    m.put(0x200a3938,24,0,0)
    initialized=[];inserted=[]
    def publish(u):
        appid=reg(u,0);assert appid==0xc9
        app=word(sentinel);assert app!=sentinel
        assert string(word(app+8))==b'com.timetable.app', string(word(app+8))
        display=word(app+28);assert display&1
        info=allocate('user',32);m.put(info,appid,display,word(app+8),word(app+12),0,0,0,0)
        m.put(0x200a3938,24,info,info);return info
    m.hooks.update({0xc4b49c0:memset,0xc0e756c:duplicate,
        0xc4372fc:lambda u:0x20077000,initializer:lambda u:initialized.append(reg(u,0))or 0,
        0xc437058:lambda u:inserted.append(reg(u,2))or 0,0xc0eb0e8:lambda u:0,
        0xc43466c:lambda u:notifications.append(reg(u,0))or 0,0xc2a47a0:publish,
        0xc25a288:lambda u:0x20078000})
    request,output=0x20079000,0x20079100;m.u.mem_write(request,b'R')
    assert call(write,0,request,1)==1
    assert call(read,0,output,16)==16
    status=struct.unpack('<4I',m.u.mem_read(output,16));assert status==(0x31305454,0,0xc9,15),status
    assert len(initialized)==12 and len(set(initialized))==12
    for page in initialized:
        assert word(page+0x30)&1 and word(page+0x48)&1 and word(page+0x4c)&1
    assert call(write,0,request,1)==1 and len(initialized)==12
    assert notifications.count(0x10000)==2
    print('PASS native app registration, 60-byte app, 112-byte pages, 12 callbacks, metadata callback +28, repeated registration and launcher refresh')
    assert word(initialized[0]+0x48)==function('tt_home_on_create')
    event=0x2007a000;m.put(event,0,0,0xffffff87,0x12345678)
    assert call(function('tt_n67_event_code'),event)==7
    assert call(function('tt_n67_event_user_data'),event)==0x12345678
    assert call(function('tt_ui_event_code'),event)==7
    assert call(function('tt_ui_event_user_data'),event)==0x12345678
    factory_args=[];styles=[];labels=[];font_calls=[]
    obj,parent=0x20081000,0x20082000
    m.hooks[0xc23ef90]=lambda u:factory_args.append(reg(u,1))or obj
    m.hooks[0xc23e908]=lambda u:0
    assert call(0xc23f09c,parent,0x27)==obj and factory_args==[parent]
    m.hooks[0xc242e8a]=lambda u:styles.append(tuple(reg(u,i)for i in range(4)))or 0
    m.hooks[0xc23e9ee]=lambda u:0
    m.hooks[0xc2665f0]=lambda u:font_calls.append((string(reg(u,0)),reg(u,1),reg(u,2)))or 0x20083000
    def label(u):
        assert styles[-1][0:3]==(parent,87,0x20083000),'font must be inherited before native v8 label construction'
        labels.append(parent);return 0x20084000
    m.hooks[0xc25ebbc]=label
    assert call(function('tt_n67_label'),parent)==0x20084000
    assert font_calls==[(b'MiSans-Regular',22,0)] and labels==[parent]
    assert styles[-1][0:3]==(0x20084000,87,0x20083000)
    call(function('tt_n67_style_prop'),obj,28,0x332211,0)
    assert styles[-1]==(obj,32,0xff112233,0)
    call(function('tt_n67_bg_color'),obj,0x123456,0)
    assert styles[-1]==(obj,32,0xff123456,0)
    print('PASS native one-argument object factory, v8 event byte/mask, font inheritance before label construction, property and color translation')
    # Run shared 10 Pro time/date pages with N67's real range/set/get helpers.
    # Virtual-list viewport, GUI allocation/layout and formatting are seams.
    m.u.hook_add(UC_HOOK_CODE,lambda u,a,n,d:trace.append(a))
    picker_class=struct.unpack_from('<I',image,0xc4349ec-0xc080000)[0]
    pickers=[];images=[];buttons=[];bindings=[];backs=[]
    def object_new(u):
        o=allocate('user',1024)
        if reg(u,0)==picker_class:pickers.append(o)
        return o
    def label_new(u):
        assert styles[-1][0:3]==(reg(u,0),87,0x20083000)
        return allocate('user',128)
    def fmt(u):
        p,n,pattern,value=[reg(u,i)for i in range(4)]
        pattern=string(pattern).decode();assert pattern in ('%d','%02d'),pattern
        b=(pattern % value).encode();m.u.mem_write(p,b[:n-1]+b'\0');return len(b)
    def selected(u):
        o,index=reg(u,0),reg(u,1)
        m.u.mem_write(o+0x80,struct.pack('<hh',index,index));return 0
    visible_item=0x20085000
    def item_view(u):
        o,index=reg(u,0),reg(u,1)
        m.put(visible_item+16,word(o+0x2d0)+index*8)
        m.u.mem_write(visible_item+20,struct.pack('<hhhh',0,-1,100,1));return visible_item
    def area(u):m.u.mem_write(reg(u,0),bytes(m.u.mem_read(reg(u,1),8)));return 0
    def title(u):return allocate('user',128)
    m.hooks.update({0xc23ef90:object_new,0xc25ebbc:label_new,0xc263e08:lambda u:0,
        0xc23af58:lambda u:0,0xc23afe2:lambda u:0,0xc23ba44:lambda u:0,0xc23baba:lambda u:0,
        0xc275500:title,0xc442118:lambda u:0,0xc0e8350:fmt,0xc258498:free,
        0xc2578e8:lambda u:allocate('user',reg(u,0)),
        0xc440e70:selected,0xc43dcb2:item_view,0xc23a580:area,
        0xc2617d8:lambda u:images.append(string(reg(u,1)))or 0,
        0xc242f7a:lambda u:buttons.append(string(reg(u,1)))or 0,
        0xc241158:lambda u:bindings.append(tuple(reg(u,i)for i in range(4)))or 1,
        0xc44d684:lambda u:backs.append(reg(u,0))or 0})
    draft=call(function('tt_ui_draft'))
    m.u.mem_write(draft+130,struct.pack('<HBBBB',2026,11,29,0,0))
    call(function('tt_ui_datetime_open'),0)
    assert call(function('tt_dt_on_create'),initialized[4],parent,0)==0
    assert len(pickers)==2
    assert [struct.unpack('<h',m.u.mem_read(o+0x2d4,2))[0]for o in pickers]==[24,60]
    for o in pickers:
        assert m.u.mem_read(o+0x2d8,2)==b'\x03\0' and m.u.mem_read(o+0x2da,1)==b'\x01'
    for o,index in zip(pickers,[11,30]):call(0xc4349f0,o,index)
    assert [int(string(call(0xc43ba44,o)))for o in pickers]==[11,30]
    call(function('on_time_confirm'),event)
    assert bytes(m.u.mem_read(draft+134,2))==bytes([11,30]) and backs==[0]
    assert b'S:/system/image/common/icon/time_top2.bin' in images
    assert b'S:/system/image/common/icon/time_bottom2.bin' in images
    assert buttons==[b'S:/system/image/settings/confirm.bin']*3
    pickers.clear()
    assert call(function('tt_date_on_create'),initialized[7],parent,0)==0
    assert len(pickers)==2
    for o,index in zip(pickers,[6,18]):call(0xc4349f0,o,index)
    assert [int(string(call(0xc43ba44,o)))for o in pickers]==[7,19]
    call(function('on_date_confirm'),event)
    assert bytes(m.u.mem_read(draft+132,2))==bytes([7,19]) and backs==[0,0]
    print('PASS shared 10 Pro time/date pages: native zoom range/selection/text, three visible rows, confirm updates draft, v8 system mask/icon paths and back navigation')


if __name__=='__main__':main()
