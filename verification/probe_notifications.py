#!/usr/bin/env python3
"""Run production notification queue + native insert/clone on exact AP images.
Heap, LV timers, event delivery and display are seams; p67's remote LVGL list
primitives are modeled. q66 uses native list instructions and executes the
reminder context consumer through its unconditional context read. No radio/display
or physical notification claim.
"""
from pathlib import Path
import argparse, hashlib, json, re, shutil, struct, subprocess, tempfile, tomllib
from elftools.elf.elffile import ELFFile
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
from o66_addresses import address_map
ROOT=Path(__file__).resolve().parents[1]


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--target',required=True,choices=['q66-4.100.188','q66-4.100.179','p67-3.101.043','n67-3.1.190','o66-3.1.33','o66-3.1.28','n66-3.1.35'])
    ap.add_argument('image',type=Path);args=ap.parse_args()
    fw=ROOT/'firmwares'/args.target;q66=args.target.startswith('q66')
    old=args.target=='q66-4.100.179'
    n67=args.target=='n67-3.1.190'
    o66=args.target.startswith('o66-')
    n66=args.target=='n66-3.1.35'
    native_addr = address_map(args.target) if o66 else lambda v:v
    base=0xc100000 if n66 else 0xc0a0000 if o66 else 0xc080000 if n67 else 0xc0c0000
    image=args.image.read_bytes();profile=tomllib.loads((fw/'profile.toml').read_text())
    assert hashlib.sha256(image).hexdigest()==profile['firmware_sha256']
    abi={k:int(v,0)for k,v in re.findall(r'#define (NOTIFY_\w+) (?:UINT32_C\()?((?:0x)?[0-9a-fA-F]+)',(fw/'notification_abi.h').read_text())}
    evidence=json.loads((fw/'symbols/notification.json').read_text())
    assert hashlib.sha256(image).hexdigest()==evidence['firmware_sha256']
    assert abi['NOTIFY_INSERT']==int(evidence['insert']['callable'],0)
    at=int(evidence['insert']['entry'],0)-base
    assert image[at:at+32].hex()==evidence['insert']['entry_32_bytes']
    assert {k:v for k,v in abi.items()if k!='NOTIFY_INSERT'}==evidence['abi']
    for w in evidence['witnesses']:
        off=int(w['address'],0)-base;expected=bytes.fromhex(w['bytes'])
        assert image[off:off+len(expected)]==expected,w['meaning']
    m=Machine(image,initialize_data=False,flash=base)
    with tempfile.TemporaryDirectory(prefix='tt-notify-')as tmp:
        tmp=Path(tmp)
        sources=['features/notification/notification.c','platform/abi/aeabi_mem.c'];objects=[]
        for source in sources:
            out=tmp/(Path(source).stem+'.o');objects.append(str(out))
            subprocess.run(['clang','--target=arm-none-eabi','-mcpu=cortex-m33','-mthumb',
                '-mfloat-abi=soft','-ffreestanding','-fno-builtin','-Os','-Wall','-Wextra','-Werror',
                '-I'+str(fw),'-I'+str(ROOT/'platform/abi'),'-I'+str(ROOT/'features/notification'),
                '-c',str(ROOT/source),'-o',str(out)],check=True)
        elf=tmp/'probe.elf'
        subprocess.run([shutil.which('ld.lld')or'/opt/homebrew/bin/ld.lld','-Ttext=0x10000000',
            '--entry=tt_notify_start',*objects,'-o',str(elf)],check=True)
        with elf.open('rb')as f:
            e=ELFFile(f);pages=set()
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD':pages.update(range(s['p_vaddr']&~4095,(s['p_vaddr']+s['p_memsz']+4095)&~4095,4096))
            for page in pages:m.u.mem_map(page,4096)
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD'and s['p_filesz']:m.u.mem_write(s['p_vaddr'],s.data())
            syms={s.name:s['st_value']for s in e.get_section_by_name('.symtab').iter_symbols()if s.name}
    def word(p):return struct.unpack('<I',m.u.mem_read(p,4))[0]
    def r(u,i):return u.reg_read([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2][i])
    def string(p):
        b=bytearray()
        while p and m.u.mem_read(p,1)[0]:b.append(m.u.mem_read(p,1)[0]);p+=1
        return b.decode()
    heap=0x20100000;allocations={};freed=set();fail=[False];timers=[];deleted=[];events=[];observed=[]
    def allocate(n):
        nonlocal heap
        p=heap;heap+=(n+7)&~7;assert heap<0x201f0000
        allocations[p]=n;m.u.mem_write(p,bytes(n));return p
    def malloc(u):return allocate(r(u,0))
    def free(u):
        p=r(u,0)
        if p:assert p in allocations and p not in freed,(hex(p),'invalid free');freed.add(p)
        return 0
    def memcpy(u):
        p,q,n=[r(u,i)for i in range(3)]
        if n:m.u.mem_write(p,bytes(m.u.mem_read(q,n)))
        return p
    def memset(u):
        p,v,n=[r(u,i)for i in range(3)]
        if n:m.u.mem_write(p,bytes([v&255])*n)
        return p
    def strcpy(u):
        p,q=r(u,0),r(u,1);m.u.mem_write(p,string(q).encode()+b'\0');return p
    def time(u):m.u.mem_write(r(u,0),struct.pack('<qq',1796083200,0));return 0
    def create_timer(u):
        if fail[0]:return 0
        timers.append((r(u,0),r(u,1)));return 0x20075000
    def delete_timer(u):deleted.append(r(u,0));return 0
    def event(u):
        assert r(u,0)==(27 if n66 else 31 if o66 else 29 if n67 else 34 if q66 else 32)and r(u,2)==1
        payload=r(u,1);assert m.u.mem_read(payload,1)==b'\x07'
        ll=word(payload+20);assert word(ll)==abi['NOTIFY_MESSAGE_SIZE']
        first=word(ll+4)if q66 or n67 or o66 or n66 else lists[ll][0]
        events.append((ll,first));return 0
    def observe(u,a,n,d):
        if a==abi['NOTIFY_INSERT']&~1:
            p=r(u,0);observed.append(bytes(m.u.mem_read(p,abi['NOTIFY_MESSAGE_SIZE'])))
    m.u.hook_add(UC_HOOK_CODE,observe)
    hooks={}
    if n66:
        for a in [0xc16ae70,0xc28ab90]:hooks[a]=malloc
        for a in [0xc16a414,0xc28b8d0]:hooks[a]=free
        def zero(u):
            p,n=r(u,0),r(u,1)
            if n:m.u.mem_write(p,bytes(n))
            return p
        hooks.update({0xc534998:memcpy,0xc534d20:memset,0xc192580:zero,
            0xc5348a8:lambda u:len(string(r(u,0)).encode()),0xc161664:strcpy,
            0xc4e7efa:time,0xc1658a4:lambda u:0,0xc448820:event,0xc1d72ac:lambda u:0,
            0xc28bcdc:create_timer,0xc28b9c4:delete_timer})
        m.put(0x20070fec,12,0,0)
    elif o66:
        for addr in [native_addr(v) for v in [0xc121dc8,0xc121d74,0xc2d9ee6,0xc2d9ef0]]:hooks[addr]=malloc
        for addr in [native_addr(v) for v in [0xc11eee8,0xc2d99f4]]:hooks[addr]=free
        def clock(u):m.u.mem_write(r(u,1),struct.pack('<qii',1796083200,0,0));return 0
        hooks.update({native_addr(0xc4e1208):memcpy,native_addr(0xc4e10a8):memset,
            native_addr(0xc4e0f80):lambda u:len(string(r(u,0)).encode()),native_addr(0xc115318):strcpy,
            native_addr(0xc0ea200):clock,native_addr(0xc119ba0):lambda u:0,native_addr(0xc457984):event,native_addr(0xc1bf66e):lambda u:0,
            native_addr(0xc2da1e0):create_timer,native_addr(0xc2d9df0):delete_timer})
        m.put(native_addr(0x20086df8),12,0,0)
    elif n67:
        for a in [0xc0f1170,0xc2578e8]:hooks[a]=malloc
        for a in [0xc0f0790,0xc258498]:hooks[a]=free
        def zero(u):
            p,n=r(u,0),r(u,1)
            if n:m.u.mem_write(p,bytes(n))
            return p
        hooks.update({0xc4b49f0:memcpy,0xc4b49c0:memset,0xc0e6740:zero,
            0xc4b4888:lambda u:len(string(r(u,0)).encode()),0xc0e69b4:strcpy,
            0xc4e169c:time,0xc0eb0e8:lambda u:0,0xc43466c:event,0xc119a74:lambda u:0,
            0xc25a288:create_timer,0xc258698:delete_timer})
        m.put(0x200a406c,12,0,0)
    elif q66:
        for a in ([0xc3514ec,0xc3511b0,0xc3abd88] if old else [0xc351724,0xc3513e8,0xc3ac8b8]):hooks[a]=malloc
        for a in ([0xc34cc7c,0xc3abdc0] if old else [0xc34cd2c,0xc3ac8f0]):hooks[a]=free
        if old:
            hooks.update({0xc721410:memcpy,0xc720f08:memset,
                0xc721270:lambda u:len(string(r(u,0)).encode()),0xc349266:strcpy,0xc34d4fc:time,0xc350364:lambda u:0,
                0xc8ea580:event,0xc3f09d6:lambda u:0,0xc8eb4c0:lambda u:0,
                0xc3abc88:create_timer,0xc3abdd8:delete_timer})
        else:
            hooks.update({0xc721100:memcpy,0xc9119a4:memcpy,0xc721458:memset,
                0xc721130:lambda u:len(string(r(u,0)).encode()),0xc349316:strcpy,0xc34d5ac:time,0xc350474:lambda u:0,
                0xc8f379c:event,0xc3f13fe:lambda u:0,0xc8f46dc:lambda u:0,
                0xc3ac7b8:create_timer,0xc3ac908:delete_timer})
        m.put(0x200877d4 if old else 0x20087648,12,0,0)
    else:
        lists={}
        def first(u):return next(iter(lists.get(r(u,0),[])),0)
        def next_node(u):
            nodes=lists.get(r(u,0),[]);p=r(u,1)
            return nodes[nodes.index(p)+1]if p in nodes and nodes.index(p)+1<len(nodes)else 0
        def insert(u):
            ll=r(u,0);p=allocate(word(ll)+8);lists.setdefault(ll,[]).insert(0,p);return p
        def move(u):
            ll,p,before=r(u,0),r(u,1),r(u,2);nodes=lists.setdefault(ll,[])
            if p in nodes:nodes.remove(p)
            nodes.insert(nodes.index(before)if before in nodes else len(nodes),p);return 0
        for a in [0xc1f903c,0xcac08e0]:hooks[a]=malloc
        hooks.update({0xcac08d0:free,0xcac1220:memcpy,0xcac0c40:memset,
            0xcac0600:strcpy,0xcac0c88:lambda u:len(string(r(u,0)).encode()),
            0xc1f15c8:time,0xc1f0d20:lambda u:0,0xca41584:event,
            0xc2dbd2c:lambda u:1,0xcac09a8:lambda u:m.put(r(u,0),r(u,1))or 0,
            0xcac0c98:first,0xcac0fb8:next_node,0xcac0d48:insert,
            0xcac0448:lambda u:len(lists.get(r(u,0),[])),0xcac09b0:move,
            0xcac0d88:lambda u:lists[r(u,0)][-1],
            0xc587ed0:create_timer,0xc588128:delete_timer})
        m.put(0x200eb90c,12,0,0)
    m.hooks.update(hooks)
    def call(name,*args):
        a=syms[name]if isinstance(name,str)else name
        for reg,v in zip([UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3],(*args,0,0,0,0)):m.u.reg_write(reg,v)
        m.u.reg_write(UC_ARM_REG_SP,0x20060000);m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
        try:m.u.emu_start(a|1,RETURN,count=4000000)
        except Exception:
            print('PC',hex(m.u.reg_read(UC_ARM_REG_PC)),'LR',hex(m.u.reg_read(UC_ARM_REG_LR)))
            raise
        assert m.u.reg_read(UC_ARM_REG_PC)==RETURN,hex(m.u.reg_read(UC_ARM_REG_PC))
        return m.u.reg_read(UC_ARM_REG_R0)
    call('tt_notify_plugin_sync_success');assert not observed
    fail[0]=True;assert call('tt_notify_start')==0xffffffff
    fail[0]=False;assert call('tt_notify_start')==0
    assert len(timers)==1 and timers[0][1]==250
    call('tt_notify_start');assert len(timers)==1
    for _ in range(2):call('tt_notify_plugin_sync_success')
    call('tt_notify_calendar_write_success');assert not observed,'worker performed native insertion'
    call(timers[0][0],0)
    assert len(observed)==len(events)==2
    for kind,(ll,p)in enumerate(events):
        raw=observed[kind];context=word(p+abi['NOTIFY_CONTEXT_OFFSET'])
        assert context==struct.unpack_from('<I',raw,abi['NOTIFY_CONTEXT_OFFSET'])[0]
        assert allocations[context-kind*abi['NOTIFY_CONTEXT_SIZE']]==7*abi['NOTIFY_CONTEXT_SIZE']
        assert bytes(m.u.mem_read(context,abi['NOTIFY_CONTEXT_SIZE']))==bytes(abi['NOTIFY_CONTEXT_SIZE'])
        assert string(word(p+abi.get('NOTIFY_TITLE_OFFSET',12)))==['插件同步成功','日程数据写入成功'][kind]
        assert string(word(p+abi.get('NOTIFY_SOURCE_OFFSET',16)))=='环间课程表'
        assert '已' in string(word(p+20))
        assert word(p+abi.get('NOTIFY_TITLE_OFFSET',12))!=struct.unpack_from('<I',raw,abi.get('NOTIFY_TITLE_OFFSET',12))[0],'native firmware did not clone title'
        assert m.u.mem_read(p+abi['NOTIFY_REMINDER_OFFSET'],1)==b'\x01'
        assert word(p+(68 if n66 else 80 if q66 else 72))==word(p+(72 if n66 else 84 if q66 else 76))==0
        assert string(word(p+28))=='/data/timetable/timetable_icon.bin'
        if q66:
            # Run the actual reminder prologue: .179 context+13, .188 context+21.
            m.u.reg_write(UC_ARM_REG_R0,ll);m.u.reg_write(UC_ARM_REG_SP,0x20060000)
            consumer,after=(0xc558619,0xc55867a) if old else (0xc55d5b5,0xc55d616)
            m.u.emu_start(consumer,after,count=1000)
            assert m.u.reg_read(UC_ARM_REG_PC)==after
    call(timers[0][0],0);assert len(events)==2,'idle timer duplicated notices'
    call('tt_notify_plugin_sync_success');call(timers[0][0],0);assert len(events)==3
    names=['tt_notify_plugin_sync_failed','tt_notify_plugin_sync_cancelled',
           'tt_notify_calendar_write_failed','tt_notify_calendar_write_cancelled',
           'tt_notify_calendar_refresh_failed']
    for name in names:call(name)
    call(timers[0][0],0)
    assert len(events)==8
    expected=['插件同步失败','插件同步已取消','日程数据写入失败','日程写入已取消','日程刷新失败']
    assert [string(word(p+abi.get('NOTIFY_TITLE_OFFSET',12))) for _,p in events[-5:]]==expected
    for _,p in events[-5:]:
        context=word(p+abi['NOTIFY_CONTEXT_OFFSET'])
        assert bytes(m.u.mem_read(context,abi['NOTIFY_CONTEXT_SIZE']))==bytes(abi['NOTIFY_CONTEXT_SIZE'])
    call('tt_notify_calendar_write_success');call('tt_notify_stop')
    assert deleted==[0x20075000]
    call(timers[0][0],0);assert len(events)==8,'stopped timer delivered notice'
    assert all(word(p+abi['NOTIFY_CONTEXT_OFFSET'])not in freed for _,p in events)
    print(f'PASS {args.target}: native insert + deep clone, success/failure/cancellation messages, worker queue/UI delivery, coalescing, no idle duplicates, stop/unload and borrowed context lifetime')

if __name__=='__main__':main()
