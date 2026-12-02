#!/usr/bin/env python3
"""N66 native registration and shared pages. GUI/font/VFS are explicit seams.
Native app install/lookup, launcher metadata and v8 factories execute; no display claim.
"""
import argparse, hashlib, json, shutil, struct, subprocess, tempfile, tomllib
from collections import deque
from pathlib import Path
from elftools.elf.elffile import ELFFile
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
ROOT=Path(__file__).resolve().parents[1]


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('image',type=Path);a=p.parse_args()
    fw=ROOT/'firmwares/n66-3.1.35';profile=tomllib.loads((fw/'profile.toml').read_text());image=a.image.read_bytes()
    assert hashlib.sha256(image).hexdigest()==profile['firmware_sha256']
    evidence=json.loads((fw/'symbols/native.json').read_text())
    for name,r in evidence['symbols'].items():
        if 'entry_32_bytes' in r:
            at=(int(r['value'],16)&~1)-0xc100000
            assert image[at:at+32].hex()==r['entry_32_bytes'],name
    m=Machine(image,False,flash=0xc100000)
    source,dest,end=struct.unpack_from('<3I',image,0x70)
    m.u.mem_write(dest,image[source-0x2c100000:source-0x2c100000+end-dest])
    objects=[p for p in (ROOT/'build/n66-3.1.35/module').glob('*.o')if not p.name.endswith('-unqlite.o')]
    with tempfile.TemporaryDirectory(prefix='tt-n66-ui-')as temp:
        elf=Path(temp)/'ui.elf'
        subprocess.run([shutil.which('ld.lld')or'/opt/homebrew/bin/ld.lld','-Ttext=0x10000000','--gc-sections','--entry=tt_register_app',*map(str,objects),'-o',str(elf)],check=True)
        with elf.open('rb')as f:
            e=ELFFile(f);pages=set()
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD':pages.update(range(s['p_vaddr']&~4095,(s['p_vaddr']+s['p_memsz']+4095)&~4095,4096))
            for page in pages:m.u.mem_map(page,4096)
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD'and s['p_filesz']:m.u.mem_write(s['p_vaddr'],s.data())
            syms={s.name:s['st_value']for s in e.get_section_by_name('.symtab').iter_symbols()if s.name}
    def reg(u,n):return u.reg_read([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3][n])
    def word(p):return struct.unpack('<I',m.u.mem_read(p,4))[0]
    def string(p):
        b=bytearray()
        while p and m.u.mem_read(p+len(b),1)[0]:
            b+=m.u.mem_read(p+len(b),1);assert len(b)<65536
        return b.decode()
    trace=deque(maxlen=16);m.u.hook_add(UC_HOOK_CODE,lambda u,a,n,d:trace.append(a))
    def call(name,*args):
        address=syms[name]if isinstance(name,str)else name
        for r,v in zip([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3],(*args,0,0,0,0)):m.u.reg_write(r,v)
        m.u.reg_write(UC_ARM_REG_SP,0x20060000);m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
        try:m.u.emu_start(address|1,RETURN,count=4000000)
        except Exception:
            print('ARM trace',[hex(a)for a in trace]);raise
        assert m.u.reg_read(UC_ARM_REG_PC)==RETURN,name
        return m.u.reg_read(UC_ARM_REG_R0)
    heap=0x20100000
    def alloc(n):
        nonlocal heap
        p=heap;heap+=(n+7)&~7;assert heap<0x201f0000
        m.u.mem_write(p,bytes(n));return p
    def memset(u):
        p,v,n=reg(u,0),reg(u,1),reg(u,2)
        if n:m.u.mem_write(p,bytes([v&255])*n)
        return p
    def memcpy(u):
        p,q,n=reg(u,0),reg(u,1),reg(u,2)
        if n:m.u.mem_write(p,bytes(m.u.mem_read(q,n)))
        return p
    def duplicate(u):
        b=string(reg(u,0)).encode()+b'\0';p=alloc(len(b));m.u.mem_write(p,b);return p
    pages=[];inserted=[];events=[];timers=[];deleted=[]
    sentinel,initializer=0x20074000,0x20075000
    m.put(0x2006e868,sentinel);m.put(sentinel,sentinel,sentinel)
    m.put(0x2006f58c+12,initializer|1)
    def create_timer(u):
        t=alloc(32);timers.append((t,reg(u,0)));return t
    m.hooks.update({0xc16ae70:lambda u:alloc(reg(u,0)),0xc28ab90:lambda u:alloc(reg(u,0)),
        0xc534d20:memset,0xc534998:memcpy,0xc44b290:lambda u:alloc(64),
        0xc44b2a8:lambda u:0,initializer:lambda u:pages.append(reg(u,0))or 0,
        0xc2ceb2c:lambda u:inserted.append(reg(u,0))or 0,
        0xc448820:lambda u:events.append(reg(u,0))or 0,
        0xc28bcdc:create_timer,0xc28b9c4:lambda u:deleted.append(reg(u,0))or 0})
    assert call('tt_register_app')==0 and len(pages)==13
    app=call(0xc458e51,0xc9);assert app==word(sentinel)
    assert string(word(app+8))=='com.timetable.app'
    assert string(call(word(app+20)))=='环间课程表'
    assert string(call(0xc458e7f,0xc9))=='环间课程表'
    assert word(app+28)!=0 and len(inserted)==1
    assert string(word(inserted[0]+4))=='环间课程表'
    for page in pages:
        for off in [0x30,0x48,0x4c,0x58,0x5c,0x60]:assert word(page+off)&1
    assert call('tt_register_app')==0 and len(pages)==13 and len(inserted)==1
    assert events.count(0x10000)==2
    print('PASS native app install/lookup, 44-byte metadata, name callback +20, 112-byte pages, launcher metadata and repeat registration')
    styles=[];sizes=[];bindings=[];text=[];directions=[];font_calls=[];backs=[]
    font=alloc(32)
    def font_new(u):
        assert string(reg(u,0))=='MiSans-Regular'
        font_calls.append(reg(u,1));return font
    def factory(u):
        cls,parent=reg(u,0),reg(u,1)
        if cls==0x2c635478:
            assert any(o==parent and prop==87 and value==font for o,prop,value,sel in styles),'label lacked inherited font'
        assert cls in [0x2c62f6f8,0x2c635478]
        return alloc(160)
    m.hooks.update({0xc274228:factory,0xc278014:lambda u:0,
        0xc2782dc:lambda u:styles.append(tuple(reg(u,i)for i in range(4)))or 0,
        0xc29ad4c:font_new,0xc27844e:lambda u:sizes.append((reg(u,0),reg(u,1),reg(u,2)))or 0,
        0xc2783aa:lambda u:0,0xc278bcc:lambda u:0,0xc27793c:lambda u:0,
        0xc273b9e:lambda u:directions.append((reg(u,0),reg(u,1)))or 0,
        0xc26f4e4:lambda u:0,0xc26f55a:lambda u:0,
        0xc2953cc:lambda u:text.append(string(reg(u,1)))or 0,
        0xc274c7c:lambda u:bindings.append(tuple(reg(u,i)for i in range(4)))or 1,
        0xc4c610c:lambda u:alloc(160),0xc279100:lambda u:0,
        0xc45e7b4:lambda u:backs.append(reg(u,0))or 0})
    files={};fds={};created=[]
    def openf(u):
        path=string(reg(u,0));flags=reg(u,1)
        if path not in files:
            if not flags&4:return 0xffffffff
            files[path]=b''
        fd=max([2,*fds])+1;fds[fd]=[path,0];return fd
    def readf(u):
        path,at=fds[reg(u,0)];b=files[path][at:at+reg(u,2)]
        fds[reg(u,0)][1]+=len(b)
        if b:m.u.mem_write(reg(u,1),b)
        return len(b)
    def writef(u):
        path,at=fds[reg(u,0)];b=bytes(m.u.mem_read(reg(u,1),reg(u,2)))
        files[path]=files[path][:at]+b;fds[reg(u,0)][1]+=len(b);return len(b)
    def clock(u):m.u.mem_write(reg(u,1),struct.pack('<qii',1796083200,0,0));return 0
    def localtime(u):
        out=reg(u,1);m.u.mem_write(out,struct.pack('<13i',0,0,0,30,10,126,1,333,0,0,0,0,0));return out
    m.hooks.update({0xc3e6c88:lambda u:0,0xc16afd4:localtime,0xc394420:openf,0xc3935e6:readf,0xc39361e:writef,
        0xc3903dc:lambda u:fds.pop(reg(u,0))and 0,
        0xc3915ec:lambda u:created.append(string(reg(u,0)))or 0,
        0xc13b1cc:clock})
    parent=alloc(160)
    assert call('tt_home_on_create',pages[0],parent,0)==0
    assert '/data/timetable/courses.json'in files and '/data/timetable'in created
    assert any('点按换日/长按选日'in s for s in text)
    assert all(w<=192 for _,w,h in sizes)
    rows=[p for p,w,h in sizes if w==184 and h in [112,72]]
    assert rows and all((p,0)in directions for p in rows)
    assert any(prop==33 and value==0 for _,prop,value,_ in styles)
    n=len(text);call('tt_home_on_resume',0);assert len(text)>n
    call('tt_about_on_create',pages[10],parent,0)
    assert '3.1.35' in text
    assert set(font_calls)<={16,18,20,24}
    call('tt_n66_bg_color',parent,0x123456,0)
    assert styles[-1]==(parent,32,0x11aa,0)
    event=alloc(16);m.put(event+8,0xffffff87,123)
    assert call('tt_ui_event_code',event)==7 and call('tt_ui_event_user_data',event)==123
    def click(index):
        cb=next(cb for obj,cb,code,data in reversed(bindings)if code==7 and data==index)
        m.put(event+8,7,index);call(cb,event)
    draft=call('tt_ui_draft');m.u.mem_write(draft+130,struct.pack('<HBBBB',2026,11,29,23,59))
    call('tt_ui_datetime_open',0);text.clear()
    call('tt_dt_on_create',pages[4],parent,0)
    assert '当前时间'in text and '23:59'in text
    click(0);click(2);click(4);call(timers[-1][1],0);assert '00:05'in text
    click(5);assert bytes(m.u.mem_read(draft+134,2))==bytes([0,5])and backs==[0]
    call('tt_dt_on_ui_destroy',0)
    assert timers[-1][0]in deleted
    assert not fds
    print('PASS first/repeated home, transparent vertical viewport, 184px cards, font inheritance, RGB565 colors, masked v8 events and confirmed list time selection')
    print('GUI classes/layout/font engine and mounted files are seams; physical display not tested.')


if __name__=='__main__':main()
