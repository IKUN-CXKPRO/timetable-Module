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
import argparse, hashlib, struct, tomllib, json
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
ROOT=Path(__file__).resolve().parents[1]

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('image',type=Path);a=p.parse_args()
    fw=ROOT/'firmwares/n67-3.1.190';profile=tomllib.loads((fw/'profile.toml').read_text());image=a.image.read_bytes()
    assert hashlib.sha256(image).hexdigest()==profile['firmware_sha256']
    m=Machine(image,False,flash=0xc080000,cpu=UC_CPU_ARM_CORTEX_M33)
    m.u.mem_map(0x3c000000,0x800000);m.u.mem_map(0xe000e000,4096)
    stages=ROOT/'build/n67-3.1.190/stages';module=(ROOT/'dist/n67-3.1.190/timetable-n67-3.1.190.elf').read_bytes()
    files={'/data/timetable/stage2.bin':(stages/'stage2.bin').read_bytes(),'/data/timetable/timetable-n67-3.1.190.elf':module}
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
    with (ROOT/'dist/n67-3.1.190/timetable-n67-3.1.190.elf').open('rb') as f:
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
    assert len(initialized)==13 and len(set(initialized))==13
    for page in initialized:
        assert word(page+0x30)&1 and word(page+0x48)&1 and word(page+0x4c)&1
    assert call(write,0,request,1)==1 and len(initialized)==13
    assert notifications.count(0x10000)==2
    print('PASS native app registration, 60-byte app, 112-byte pages, 13 callbacks, metadata callback +28, repeated registration and launcher refresh')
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
    # P67/N67 now select the same list interaction as O66/Q66. Run actual
    # shared pages, row event dispatch and target UI adapter; layout is a seam.
    text=[];bindings=[];backs=[];timers=[];deleted=[];destroyed=[]
    def object_new(u):return allocate('user',1024)
    def label_new(u):
        assert styles[-1][0:3]==(reg(u,0),87,0x20083000)
        return allocate('user',128)
    def timer(u):
        result=allocate('user',32);timers.append((result,reg(u,0)));return result
    m.hooks.update({0xc23ef90:object_new,0xc25ebbc:label_new,
        0xc263e08:lambda u:text.append(string(reg(u,1)).decode())or 0,
        0xc23af58:lambda u:0,0xc23afe2:lambda u:0,0xc23c8b8:lambda u:0,
        0xc23ba44:lambda u:0,0xc23baba:lambda u:0,0xc275500:object_new,
        0xc242784:lambda u:destroyed.append(reg(u,0))or 0,
        0xc241158:lambda u:bindings.append(tuple(reg(u,i)for i in range(4)))or 1,
        0xc44d684:lambda u:backs.append(reg(u,0))or 0,
        0xc25a288:timer,0xc258698:lambda u:deleted.append(reg(u,0))or 0})
    def click(index):
        cb=next(cb for obj,cb,code,data in reversed(bindings) if code==7 and data==index)
        m.put(event+8,7,index);call(cb,event)
    draft=call(function('tt_ui_draft'))
    m.u.mem_write(draft+130,struct.pack('<HBBBB',2026,11,29,23,59))
    call(function('tt_ui_datetime_open'),0)
    assert call(function('tt_dt_on_create'),initialized[4],parent,0)==0
    assert '当前时间' in text and '23:59' in text and '分钟 +5' in text
    click(0);click(2);click(4)
    assert bytes(m.u.mem_read(draft+134,2))==bytes([23,59]),'selection saved before confirmation'
    call(timers[-1][1],0);assert '00:05' in text
    click(5)
    assert bytes(m.u.mem_read(draft+134,2))==bytes([0,5]) and backs==[0]
    call(function('tt_dt_on_ui_destroy'),0);assert deleted==[timers[0][0]]
    # Home card month change clamps leap-February, and confirmation writes
    # the caller's date. Closing an unconfirmed selection changes nothing.
    home=0x20086000;m.u.mem_write(home,struct.pack('<HBB',2028,1,31))
    call(function('tt_ui_home_date_open'),home,home+2,home+3)
    text.clear()
    assert call(function('tt_date_on_create'),initialized[7],parent,0)==0
    assert '当前日期' in text and '向后一周' in text and '月份 +1' in text
    click(0);call(timers[-1][1],0);assert '2028/02/29' in text
    assert bytes(m.u.mem_read(home,4))==struct.pack('<HBB',2028,1,31)
    click(6);assert bytes(m.u.mem_read(home,4))==struct.pack('<HBB',2028,2,29)
    call(function('tt_date_on_ui_destroy'),0)
    assert call(function('tt_date_on_create'),initialized[7],parent,0)==0
    click(2);call(function('tt_date_on_ui_destroy'),0)
    assert bytes(m.u.mem_read(home,4))==struct.pack('<HBB',2028,2,29)
    # Reopen creates a fresh timer; prepare-unload also releases live timers.
    assert call(function('tt_date_on_create'),initialized[7],parent,0)==0
    call(function('tt_datetime_stop_timers'))
    assert deleted==[t for t,cb in timers]
    assert backs==[0,0]
    print('PASS shared P67/N67 list date/time pages: native row dispatch, increments/wrap, leap-day clamp, home date confirmation/cancel, redraw and timer cleanup')
    # Settings entries open an independent page; mutations are persisted from
    # the UI timer, never by deleting the current event target in its callback.
    files['/data/timetable/courses.json']=json.dumps({'name':'Settings test','startDate':'2026-11-30','totalWeeks':18,'courses':[],'settings':{'reminderOn':True,'reminderTimes':[0,10]}}).encode()
    saves=[];navigations=[]
    def save_options(u):
        raw=bytes(m.u.mem_read(reg(u,0),24));saves.append(raw)
        values=struct.unpack('<10H4B',raw);count,on,alarm,countdown=values[10:]
        current=json.loads(files['/data/timetable/courses.json']);current['settings']={'reminderTimes':list(values[:count]),'reminderOn':bool(on),'alarmOn':bool(alarm),'countdownOn':bool(countdown)}
        files['/data/timetable/courses.json']=json.dumps(current).encode();return 0
    m.hooks[function('tt_course_settings_save')&~1]=save_options
    m.hooks[0xc49e274]=lambda u:navigations.append(reg(u,0)&0xffff)or 0
    text.clear();call(function('tt_settings_on_create'),initialized[8],parent,0)
    assert all(label in text for label in ['提醒时间','闹钟提醒','倒计时提醒'])
    click(4);assert navigations[-1]==12
    call(function('tt_options_on_create'),initialized[12],parent,0)
    assert '已选 · 点击取消' in text and '未选 · 点击选择' in text
    click(2);assert not saves
    call(timers[-1][1],0)
    assert struct.unpack('<10H4B',saves[-1])[10:]==(3,1,0,0)
    assert struct.unpack('<3H',saves[-1][:6])==(0,5,10)
    click(999);call(function('tt_options_on_ui_destroy'),0)
    for kind,flag in [(1,22),(2,23)]:
        call(function('tt_course_options_open'),kind)
        call(function('tt_options_on_create'),initialized[12],parent,0)
        click(0)
        if kind==1:
            before=len(destroyed);call(function('tt_options_on_pause'),0)
            assert len(destroyed)==before,'pause must not destroy an event target'
        else:call(timers[-1][1],0)
        assert saves[-1][flag]==1
        call(function('tt_options_on_ui_destroy'),0)
    print('PASS settings summary, reminder multi-select, alarm/countdown entries and toggles, deferred persistence and return')




if __name__=='__main__':main()
