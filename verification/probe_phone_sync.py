#!/usr/bin/env python3
"""Execute production ARM bridge/codec using exact-target crypto instructions.
Adapted from Chaos probe_chaos_connect.py (AGPL-3.0-only).
AES primitive, timers, file dispatch and radio are explicit test seams.
"""
from pathlib import Path
import argparse, hashlib, shutil, struct, subprocess, tempfile, re, tomllib
from elftools.elf.elffile import ELFFile
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
from o66_addresses import address_map
from test_phone_sync import frame
ROOT=Path(__file__).resolve().parents[1]

def main():
    parser=argparse.ArgumentParser();parser.add_argument('image',type=Path)
    parser.add_argument('--target',default='p67-3.101.043',choices=['p67-3.101.043','q66-4.100.188','q66-4.100.179','n67-3.1.190','o66-3.1.33','o66-3.1.28','n66-3.1.35'])
    args=parser.parse_args();image=args.image.read_bytes();q66=args.target.startswith('q66-')
    old=args.target=='q66-4.100.179'
    n67=args.target=='n67-3.1.190'
    o66=args.target.startswith('o66-')
    n66=args.target=='n66-3.1.35'
    native_addr = address_map(args.target) if o66 else lambda v:v
    expected=tomllib.loads((ROOT/'firmwares'/args.target/'profile.toml').read_text())['firmware_sha256']
    assert hashlib.sha256(image).hexdigest()==expected
    abi={k:int(v,0) for k,v in re.findall(r'#define (\w+) (0x[0-9a-fA-F]+|[0-9]+)u?',(ROOT/'firmwares'/args.target/'sync_abi.h').read_text())}
    buffered=abi.get('L2_RX_BUFFERED',0)
    m=Machine(image,initialize_data=not (q66 or n67 or o66 or n66),flash=0xc100000 if n66 else 0xc0a0000 if o66 else 0xc080000 if n67 else 0xc0c0000)
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);objects=[]
        for name in ['platform/backends/chaos_connect/bridge.c','features/phone_sync/protocol/chaos_connect.c','verification/phone_sync/arm.c','platform/abi/aeabi_mem.c']:
            obj=tmp/(Path(name).stem+'.o');objects.append(str(obj))
            subprocess.run(['clang','--target=arm-none-eabi','-mcpu=cortex-m33','-mthumb','-mfloat-abi=soft',
                '-ffreestanding','-fno-builtin','-ffunction-sections','-fdata-sections','-Os','-Wall','-Wextra','-Werror',
                '-I'+str(ROOT/'features/phone_sync/protocol'),'-I'+str(ROOT/'firmwares'/args.target),
                '-c',str(ROOT/name),'-o',str(obj)],check=True)
        elf=tmp/'probe.elf';ld=shutil.which('ld.lld') or '/opt/homebrew/bin/ld.lld'
        subprocess.run([ld,'-Ttext=0x10000000','--entry=chaos_bridge_start',*objects,'-o',str(elf)],check=True)
        with elf.open('rb') as file:
            e=ELFFile(file);pages=set()
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD':pages.update(range(s['p_vaddr']&~4095,(s['p_vaddr']+s['p_memsz']+4095)&~4095,4096))
            for page in pages:m.u.mem_map(page,4096)
            for s in e.iter_segments():
                if s['p_type']=='PT_LOAD' and s['p_filesz']:m.u.mem_write(s['p_vaddr'],s.data())
            syms={s.name:s['st_value'] for s in e.get_section_by_name('.symtab').iter_symbols() if s.name}
        def call(addr,*args):
            if isinstance(addr,str):addr=syms[addr]
            for reg,value in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),(*args,0,0,0,0)):m.u.reg_write(reg,value)
            m.u.reg_write(UC_ARM_REG_SP,0x2001e000);m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
            m.u.emu_start(addr|1,RETURN,count=4000000)
            assert m.u.reg_read(UC_ARM_REG_PC)==RETURN
            return m.u.reg_read(UC_ARM_REG_R0)
        def word(addr):return struct.unpack('<I',m.u.mem_read(addr,4))[0]
        h=0x123;session=[0x20058000];crypto=0x20059000;head=abi['L2_CONNECTIONS'];node=0x2005a000;conn=0x2005b000;buf=0x20060000
        m.put(head,0,node);m.put(node,head,head,0,conn);m.put(conn+12,0x20017001)
        m.u.mem_write(conn+6,struct.pack('<H',h))
        # Initialize the firmware's actual field, independently of the port's
        # macro. Otherwise a wrong offset in the port also makes the test pass.
        native_mtu_offset=0x4a if n67 or n66 else 0x52 if old or o66 else 0x6c
        m.u.mem_write(conn+native_mtu_offset,struct.pack('<H',4096))
        if q66 or n67 or o66 or n66:
            mtu_reader=0xc558c66 if n66 else native_addr(0xc59adc2) if o66 else 0xc54bdb6 if n67 else 0xc98ca84 if old else 0xc997c72
            expected=bytes([0xb4 if n67 or o66 or n66 else 0xb5,0xf8,native_mtu_offset,0x30])
            off=mtu_reader-(0xc100000 if n66 else 0xc0a0000 if o66 else 0xc080000 if n67 else 0xc0c0000)
            assert image[off:off+4]==expected,'Native SAR MTU instruction changed'
            m.u.reg_write(UC_ARM_REG_R4 if n67 or o66 or n66 else UC_ARM_REG_R5,conn)
            m.u.emu_start(mtu_reader|1,mtu_reader+4,count=1)
            assert m.u.reg_read(UC_ARM_REG_R3)==4096
        if n66:
            # Independent native timer producers identify the two task owners.
            # The miwear_bluetooth frontend loop is a third loop, not SAR's owner.
            assert struct.unpack_from('<I',image,0xc3cfdb4-0xc100000)[0]==abi['BT_LOOP']
            assert struct.unpack_from('<I',image,0xc2a2fc8-0xc100000)[0]==abi['OWNER_LOOP']
        m.put(abi['OWNER_LOOP'],0x2005c000);m.put(abi['BT_LOOP'],0x2005d000)
        if q66 or n67 or o66 or n66:
            # Execute the exact native lookup: sessions and SAR connections
            # use distinct lists, even though both contain a handle field.
            session_head=0x2007c6a4 if n66 else native_addr(0x2009269c) if o66 else 0x200aef64 if n67 else 0x200a5024 if old else 0x200a525c
            m.put(session_head,session[0],session[0]);m.put(session[0],session_head,session_head)
            m.u.mem_write(session[0]+14,struct.pack('<H',h))
            assert call(abi['L2_SESSION'],h)==session[0]
            assert call(abi['L2_SESSION'],h+1)==0
            # Native timer init writes the exact q66 header on an owner loop.
            loop=0x2005c000;native_timer=0x20061000
            m.put(loop+8,loop+8,loop+8)
            m.u.mem_write(native_timer,bytes(88)+b'guard88!')
            assert call(abi['TIMER_INIT'],loop,native_timer)==0
            assert word(native_timer+4)==loop and m.u.mem_read(native_timer+8,1)==b'\x0d'
            assert word(native_timer+44)==8
            assert bytes(m.u.mem_read(native_timer+88,8))==b'guard88!'
        m.hooks[abi['L2_SESSION']&~1]=lambda u:session[0] if u.reg_read(UC_ARM_REG_R0)==h else 0
        for addr in [abi['L2_TIMER_DELETE']&~1,abi['TIMER_INIT']&~1,abi['TIMER_START']&~1]:m.hooks[addr]=lambda u:0
        m.hooks[abi['L2_TIMER']&~1]=lambda u:0x2005e000
        closes=[]
        m.hooks[abi['UV_CLOSE']&~1]=lambda u:closes.append((u.reg_read(UC_ARM_REG_R0),u.reg_read(UC_ARM_REG_R1))) or 0
        original=[]
        def passthrough(u):
            p=u.reg_read(UC_ARM_REG_R3);sp=u.reg_read(UC_ARM_REG_SP)
            if buffered:
                offset=word(sp);n=word(sp+4)
                assert offset==2 and p==buf
                p+=17+offset
            else:n=word(sp)
            original.append(bytes(m.u.mem_read(p,n)));return 0
        m.hooks[abi['L2_RX']&~1]=passthrough
        m.hooks[0x20017000]=passthrough # pre-existing hook must be chained
        m.hooks[0xc553894 if n66 else native_addr(0xc594f00) if o66 else 0xc5469e0 if n67 else 0xc986c28 if old else 0xc9918d8 if q66 else 0xc7d05b4]=lambda u:crypto
        m.u.mem_write(crypto,bytes(range(64))+b'\x01'+bytes(15));before=bytes(m.u.mem_read(crypto,64))
        for addr in ([0xc217f68,0xc217f90,0xc19307a,0xc193b04,0xc19308a] if n66 else [native_addr(v) for v in [0xc1d9730,0xc1d9758,0xc15dbe8,0xc160594,0xc15ec6c]] if o66 else [0xc16c354,0xc16c37c,0xc12e7e4,0xc13115c,0xc12e7f4] if n67 else [0xc7f5868,0xc7f55b8,0xc36d234,0xc36d260,0xc36da08] if old else [0xc7fe44c,0xc7fe19c,0xc36db60,0xc36db8c,0xc36e334] if q66 else [0xc702828,0xc702850,0xc240de8,0xc240e4c,0xc240df8]):m.hooks[addr]=lambda u:0
        if q66 or n67 or o66 or n66:
            def memcpy(u):
                dst=u.reg_read(UC_ARM_REG_R0);src=u.reg_read(UC_ARM_REG_R1);n=u.reg_read(UC_ARM_REG_R2)
                if n:m.u.mem_write(dst,bytes(m.u.mem_read(src,n)))
                return dst
            def memset(u):
                dst=u.reg_read(UC_ARM_REG_R0);value=u.reg_read(UC_ARM_REG_R1)&255;n=u.reg_read(UC_ARM_REG_R2)
                if n:m.u.mem_write(dst,bytes([value])*n)
                return dst
            m.hooks[0xc534998 if n66 else native_addr(0xc4e1208) if o66 else 0xc4b49f0 if n67 else 0xc721410 if old else 0xc721100]=memcpy;m.hooks[0xc534d20 if n66 else native_addr(0xc4e10a8) if o66 else 0xc4b49c0 if n67 else 0xc720f08 if old else 0xc721458]=memset
        def aes(u):
            n=u.reg_read(UC_ARM_REG_R1);sp=u.reg_read(UC_ARM_REG_SP);src=word(sp+4);dst=word(sp+8)
            m.u.mem_write(dst,bytes(x^0xa5 for x in m.u.mem_read(src,n)));m.u.mem_write(u.reg_read(UC_ARM_REG_R3),bytes(16));return 0
        m.hooks[0xc197b10 if n66 else native_addr(0xc160c74) if o66 else 0xc131944 if n67 else 0xc36d986 if old else 0xc36e2b2 if q66 else 0xc242650]=aes
        attempts=[];fail=[True]
        def send(u):
            p=u.reg_read(UC_ARM_REG_R1);n=struct.unpack('<H',m.u.mem_read(p+8,2))[0];payload=word(p+4)
            assert bytes(m.u.mem_read(p,2))==b'\x01\x02'
            plain=bytes(m.u.mem_read(payload,n));m.u.mem_write(payload,bytes(x^0xa5 for x in plain));attempts.append(plain)
            if fail[0]:fail[0]=False;return 0xffffffff
            return 0
        m.hooks[abi['L2_SEND']&~1]=send
        # A loaded module is silent until the receive action opens the gate.
        assert call('chaos_bridge_enabled')==0
        assert call('chaos_bridge_start')==0xffffffff
        assert word(conn+12)==0x20017001
        call('chaos_bridge_set_enabled',1);assert call('chaos_bridge_start')==0
        call('boot_tick');call('owner_tick');receive=word(conn+12);assert receive==syms['receive']
        def v(n):
            out=bytearray()
            while n>=128:out.append((n&127)|128);n>>=7
            out.append(n);return bytes(out)
        def blob(tag,p):return v(tag*8+2)+v(len(p))+p
        def packet(f,pid,namespace=b'TimetableConnect'):
            basic=blob(1,namespace)+blob(2,b'')
            return b'\x08\x00\x10'+v(pid)+blob(22,blob(9,blob(1,basic)+blob(2,f)))
        def rx(f,pid=0x12340001,namespace=b'TimetableConnect',ch=1,capacity=None):
            encrypted=bytes(x^0xa5 for x in packet(f,pid,namespace))
            if buffered:
                m.u.mem_write(buf,bytes(19)+encrypted)
                m.u.mem_write(buf+12,struct.pack('<HH',len(encrypted)+2 if capacity is None else capacity,len(encrypted)+2))
            else:m.u.mem_write(buf,encrypted)
            for reg,value in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),(h,ch,2,buf)):m.u.reg_write(reg,value)
            m.put(0x2001e000,*((2,len(encrypted)) if buffered else (len(encrypted),)));m.u.reg_write(UC_ARM_REG_SP,0x2001e000);m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
            m.u.emu_start(receive|1,RETURN,count=4000000);assert m.u.reg_read(UC_ARM_REG_PC)==RETURN
            return encrypted
        for ns in (b'ChaosConnect',b'OtherApp'):
            wire=rx(frame(1),namespace=ns);assert original[-1]==wire
        if buffered:
            previous=len(original);wire=rx(frame(1),capacity=0)
            assert len(original)==previous+1 and original[-1]==wire
            call('owner_tick');assert word(syms['test_dispatches'])==0
        assert bytes(m.u.mem_read(crypto,64))==before
        rx(frame(1));call('owner_tick')
        if word(syms['test_dispatches'])!=1:
            call('bt_tick')
            if attempts:
                at=attempts[-1].find(b'CCN1')
                if at>=0:print('HELLO response status:',attempts[-1][at+7])
            raise AssertionError('Native SAR MTU was initialized, but HELLO was not dispatched')
        assert word(syms['test_chunk'])==2048
        call('bt_tick');call('bt_tick');assert len(attempts)==2 and attempts[0]==attempts[1]
        assert b'TimetableConnect' in attempts[0]
        # CRC failure is dropped without forwarding private traffic.
        count=word(syms['test_dispatches']);previous=len(original)
        damaged=bytearray(frame(1));damaged[12]^=1;rx(bytes(damaged));call('owner_tick')
        assert word(syms['test_dispatches'])==count and len(original)==previous
        # Request/prefix validation and stale session isolation.
        rx(frame(0x30,2),pid=0x12340003);call('owner_tick');assert word(syms['test_dispatches'])==1
        rx(frame(0x30,2),pid=0x98760002);call('owner_tick');assert word(syms['test_dispatches'])==1
        rx(frame(1,2),pid=0x98760002);call('owner_tick');assert word(syms['test_dispatches'])==2
        session[0]=0;call('owner_tick');call('bt_tick');assert len(attempts)==2
        session[0]=0x20058000
        # Negotiate a fresh session and process a full eight-request window.
        rx(frame(1));call('owner_tick');call('bt_tick')
        count=word(syms['test_dispatches'])
        for req in range(2,10):rx(frame(0x30,req),0x12340000|req)
        for _ in range(4):call('owner_tick');call('bt_tick')
        assert word(syms['test_dispatches'])==count+8
        # Cancel immediately gates queued and new traffic. Reopening must not
        # replay frames from the previous receiving epoch.
        rx(frame(0x30,10),0x1234000a)
        count=word(syms['test_dispatches'])
        call('chaos_bridge_set_enabled',0)
        assert call('chaos_bridge_enabled')==0
        rx(frame(1));call('owner_tick');call('bt_tick')
        assert word(syms['test_dispatches'])==count
        assert word(conn+12)==0x20017001
        call('chaos_bridge_set_enabled',1);assert call('chaos_bridge_start')==0
        for _ in range(8):call('owner_tick');call('bt_tick')
        assert word(syms['test_dispatches'])==count
        assert word(conn+12)==receive
        rx(frame(1));call('owner_tick');call('bt_tick')
        assert word(syms['test_dispatches'])==count+1
        # Shutdown closes on the two owners and waits for their completion callbacks.
        rx(frame(1));call('owner_tick')
        # If a later module wraps our RX, do not unload code it still references.
        m.put(conn+12,0x20017101)
        assert call('chaos_bridge_prepare_unload')==0xfffffff0
        call('owner_tick');call('bt_tick');assert len(closes)==1
        assert call('chaos_bridge_prepare_unload')==0xfffffff0
        m.put(conn+12,receive)
        call('owner_tick');assert len(closes)==2
        assert word(conn+12)==0x20017001
        assert call('chaos_bridge_prepare_unload')==0xfffffff0
        for handle,callback in closes:call(callback,handle)
        assert call('chaos_bridge_prepare_unload')==0
        assert call('chaos_bridge_start')==0xffffffff
        print(args.target, 'PASS ARM: idle gate, cancel/reopen and stale-frame rejection, namespace passthrough, real crypto wrapper, handshake/prefix, immutable send retry, lost session, eight-frame window, hook chaining/unload guard, asynchronous unload')
        print('Firmware instruction/host evidence only; physical plugin and Bluetooth remain untested.')

if __name__=='__main__':main()
