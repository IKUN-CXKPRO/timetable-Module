#!/usr/bin/env python3
"""Execute production ARM bridge/codec using exact .043 crypto instructions.
Adapted from Chaos probe_chaos_connect.py (AGPL-3.0-only).
AES primitive, timers, file dispatch and radio are explicit test seams.
"""
from pathlib import Path
import argparse, hashlib, shutil, struct, subprocess, tempfile
from elftools.elf.elffile import ELFFile
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
from test_phone_sync import frame
ROOT=Path(__file__).resolve().parents[1]

def main():
    parser=argparse.ArgumentParser();parser.add_argument('image',type=Path)
    image=parser.parse_args().image.read_bytes()
    assert hashlib.sha256(image).hexdigest()=='519307675665e4866d722a8119a98589c397b614ac3294cb87bfc86de45756ec'
    m=Machine(image)
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp);objects=[]
        for name in ['platform/backends/chaos_connect/bridge.c','features/phone_sync/protocol/chaos_connect.c','verification/phone_sync/arm.c','platform/abi/aeabi_mem.c']:
            obj=tmp/(Path(name).stem+'.o');objects.append(str(obj))
            subprocess.run(['clang','--target=arm-none-eabi','-mcpu=cortex-m33','-mthumb','-mfloat-abi=soft',
                '-ffreestanding','-fno-builtin','-ffunction-sections','-fdata-sections','-Os','-Wall','-Wextra','-Werror',
                '-I'+str(ROOT/'features/phone_sync/protocol'),'-I'+str(ROOT/'firmwares/10pro-3.101.043'),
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
        h=0x123;session=[0x20058000];crypto=0x20059000;head=0x200e16b8;node=0x2005a000;conn=0x2005b000;buf=0x20060000
        m.put(head,0,node);m.put(node,head,head,0,conn);m.put(conn+12,0x20017001)
        m.u.mem_write(conn+6,struct.pack('<H',h));m.u.mem_write(conn+0x52,struct.pack('<H',4096))
        m.put(0x20125700,0x2005c000);m.put(0x201259e4,0x2005d000)
        m.hooks[0xc7d7e94]=lambda u:session[0] if u.reg_read(UC_ARM_REG_R0)==h else 0
        for addr in [0xc588128,0xc2e3994,0xc2e3b84]:m.hooks[addr]=lambda u:0
        m.hooks[0xc587ed0]=lambda u:0x2005e000
        closes=[]
        m.hooks[0xc2db874]=lambda u:closes.append((u.reg_read(UC_ARM_REG_R0),u.reg_read(UC_ARM_REG_R1))) or 0
        original=[]
        m.hooks[0xc7d6e6c]=lambda u:original.append(bytes(m.u.mem_read(u.reg_read(UC_ARM_REG_R3),word(u.reg_read(UC_ARM_REG_SP))))) or 0
        m.hooks[0x20017000]=m.hooks[0xc7d6e6c] # pre-existing hook must be chained
        m.hooks[0xc7d05b4]=lambda u:crypto
        m.u.mem_write(crypto,bytes(range(64))+b'\x01'+bytes(15));before=bytes(m.u.mem_read(crypto,64))
        for addr in [0xc702828,0xc702850,0xc240de8,0xc240e4c,0xc240df8]:m.hooks[addr]=lambda u:0
        def aes(u):
            n=u.reg_read(UC_ARM_REG_R1);sp=u.reg_read(UC_ARM_REG_SP);src=word(sp+4);dst=word(sp+8)
            m.u.mem_write(dst,bytes(x^0xa5 for x in m.u.mem_read(src,n)));m.u.mem_write(u.reg_read(UC_ARM_REG_R3),bytes(16));return 0
        m.hooks[0xc242650]=aes
        attempts=[];fail=[True]
        def send(u):
            p=u.reg_read(UC_ARM_REG_R1);n=struct.unpack('<H',m.u.mem_read(p+8,2))[0];payload=word(p+4)
            assert bytes(m.u.mem_read(p,2))==b'\x01\x02'
            plain=bytes(m.u.mem_read(payload,n));m.u.mem_write(payload,bytes(x^0xa5 for x in plain));attempts.append(plain)
            if fail[0]:fail[0]=False;return 0xffffffff
            return 0
        m.hooks[0xc7d719c]=send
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
        def rx(f,pid=0x12340001,namespace=b'TimetableConnect',ch=1):
            encrypted=bytes(x^0xa5 for x in packet(f,pid,namespace));m.u.mem_write(buf,encrypted)
            for reg,value in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),(h,ch,2,buf)):m.u.reg_write(reg,value)
            m.put(0x2001e000,len(encrypted));m.u.reg_write(UC_ARM_REG_SP,0x2001e000);m.u.reg_write(UC_ARM_REG_LR,RETURN|1)
            m.u.emu_start(receive|1,RETURN,count=4000000);assert m.u.reg_read(UC_ARM_REG_PC)==RETURN
            return encrypted
        for ns in (b'ChaosConnect',b'OtherApp'):
            wire=rx(frame(1),namespace=ns);assert original[-1]==wire
        assert bytes(m.u.mem_read(crypto,64))==before
        rx(frame(1));call('owner_tick');assert word(syms['test_dispatches'])==1
        assert word(syms['test_chunk'])==2048
        call('bt_tick');call('bt_tick');assert len(attempts)==2 and attempts[0]==attempts[1]
        assert b'TimetableConnect' in attempts[0]
        # CRC failure is dropped without forwarding private traffic.
        count=word(syms['test_dispatches']);old=len(original)
        damaged=bytearray(frame(1));damaged[12]^=1;rx(bytes(damaged));call('owner_tick')
        assert word(syms['test_dispatches'])==count and len(original)==old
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
        print('PASS ARM: idle gate, cancel/reopen and stale-frame rejection, namespace passthrough, real crypto wrapper, handshake/prefix, immutable send retry, lost session, eight-frame window, hook chaining/unload guard, asynchronous unload')
        print('Firmware instruction/host evidence only; physical plugin and Bluetooth remain untested.')

if __name__=='__main__':main()
