#!/usr/bin/env python3
"""q66/N67 storage regression using production ARM objects and exact firmware.

Requires a completed q66 build, Unicorn and pyelftools. Heap, clock, fd I/O,
inode lookup and mount operations are explicit in-memory seams. Native rename
and the complete production file engine / UnQLite / calendar code execute.
This is not physical flash, Bluetooth or system calendar UI verification.
"""
from pathlib import Path
import argparse
import hashlib
import shutil
import struct
import subprocess
import tempfile
import tomllib

from elftools.elf.elffile import ELFFile
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
from o66_addresses import address_map
from test_phone_sync import frame, path
import zlib

ROOT = Path(__file__).resolve().parents[1]
SEAMS = r'''
#include "chaos_connect.h"
unsigned probe_status, probe_op, probe_replies, probe_commits, calendar_notices, calendar_failures, calendar_refresh_failures;
void tt_notify_plugin_sync_failed(void){}
void tt_notify_plugin_sync_cancelled(void){}
void tt_notify_calendar_write_failed(void){calendar_failures++;}
void tt_notify_calendar_refresh_failed(void){calendar_refresh_failures++;}
void tt_notify_calendar_write_success(void){calendar_notices++;}
uint32_t chaos_connect_android_policy(void){return 0;}
uint32_t chaos_connect_plugin_policy(void){return 0;}
uint32_t chaos_connect_android_mask(void){return 31;}
uint32_t chaos_connect_plugin_mask(void){return 31;}
uint32_t chaos_connect_now_ms(void){return 100;}
uint32_t chaos_connect_policy(void){return 2;}
uint32_t chaos_connect_take_decision(uint32_t token){(void)token;return 1;}
void chaos_connect_state(uint32_t flags,uint32_t token){(void)flags;(void)token;}
void chaos_connect_log(const char *s){(void)s;}
uint32_t chaos_bridge_enabled(void){return 1;}
void tt_sync_file_committed(const char *s){(void)s;probe_commits++;}
int cc_reply(uint8_t flags,uint8_t op,uint8_t status,uint16_t req,const void *p,uint32_t n){
 (void)req;(void)p;(void)n;
 if(flags==CC_RESPONSE){probe_status=status;probe_op=op;probe_replies++;}
 return 0;
}
int probe_dispatch(const uint8_t *p,unsigned n){
 struct cc_frame f;int rc=cc_decode(p,n,&f);if(!rc)cc_files_dispatch(&f);return rc;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--target', default='q66-4.100.188', choices=['q66-4.100.188','q66-4.100.179','n67-3.1.190','o66-3.1.33','o66-3.1.28','n66-3.1.35'])
    args = parser.parse_args()
    old=args.target=='q66-4.100.179'
    n67=args.target=='n67-3.1.190'
    o66=args.target.startswith('o66-')
    n66=args.target=='n66-3.1.35'
    compact=n67 or o66 or n66
    expected=tomllib.loads((ROOT/'firmwares'/args.target/'profile.toml').read_text())['firmware_sha256']
    # Exact native hook boundaries, recovered by matching bodies and callees.
    mapping={
        0xc342c94:0xc342c1c,0xc33822c:0xc33818c,0xc33d7c4:0xc33d74c,
        0xc33dc8e:0xc33dc16,0xc33d550:0xc33d4d8,0xc33dca6:0xc33dc2e,
        0xc33dc2c:0xc33dbb4,0xc349796:0xc3496e6,0xc33d5a4:0xc33d52c,
        0xc3513e8:0xc3511b0,0xc34cd2c:0xc34cc7c,0xc349538:0xc349488,
        0xc34d58c:0xc34d4dc,0xc33e96c:0xc33e8f4,0xc351724:0xc3514ec,
        0xc350d10:0xc350c00,0xc3ac8b8:0xc3abd88,0xc3ac8f0:0xc3abdc0,
        0xc721100:0xc721410,0xc721458:0xc720f08,0xc350474:0xc350364,
        0xc34d50c:0xc34d45c,0xc34fdfc:0xc34fcec,0xc6e2168:0xc6daa68,
        0xc8f38b0:0xc8ea694,0xc8f379c:0xc8ea580,0xc535740:0xc530b88,
        0xc8ca364:0xc8cd004,0xc338348:0xc338278,0xc721290:0xc7210a8,
    }
    if n67:
        mapping={
            0xc342c94:0xc37e30c,0xc33822c:0xc37dba4,0xc33d7c4:0xc37f458,
            0xc33dc8e:0xc37f0fc,0xc33d550:0xc37e1f4,0xc33dca6:0xc37fe20,
            0xc33dc2c:0xc37fe00,0xc349796:0xc0e4a70,0xc33d5a4:0xc37e248,
            0xc3513e8:0xc0f1170,0xc34cd2c:0xc0f0790,0xc349538:0xc0e4120,
            0xc34d58c:0xc0bb094,0xc33e96c:0xc37fc56,0xc351724:0xc0f1170,
            0xc350d10:0xc0f10bc,0xc3ac8b8:0xc2578e8,0xc3ac8f0:0xc258498,
            0xc721100:0xc4b49f0,0xc721458:0xc4b49c0,0xc350474:0xc0eb0e8,
            0xc34fdfc:0xc0f12d4,0xc6e2168:0xc43a180,0xc8f38b0:0xc435b28,
            0xc8f379c:0xc43466c,0xc535740:0xc28d8e8,
            0xc8ca364:0xc379ffc,0xc338348:0xc379d84,0xc721290:0xc4b4c78,
        }
    if o66:
        mapping={
            0xc342c94:0xc39547c,0xc33822c:0xc394d10,0xc33d7c4:0xc3955dc,
            0xc33dc8e:0xc395ac6,0xc33d550:0xc395374,0xc33dca6:0xc395b0e,
            0xc33dc2c:0xc395aa8,0xc349796:0xc1137aa,0xc33d5a4:0xc3953c0,
            0xc3513e8:0xc121dc8,0xc34cd2c:0xc11eee8,0xc349538:0xc112e00,
            0xc34d58c:0xc0ea200,0xc33e96c:0xc3959b8,0xc351724:0xc121d74,
            0xc350d10:0xc1225e4,0xc3ac8b8:0xc2d9ef0,0xc3ac8f0:0xc2d99f4,
            0xc721100:0xc4e1208,0xc721458:0xc4e10a8,0xc350474:0xc119ba0,
            0xc34fdfc:0xc11cff0,0xc6e2168:0xc450050,0xc8f38b0:0xc52aedc,
            0xc8f379c:0xc457984,0xc535740:0xc253668,
            0xc8ca364:0xc511100,0xc338348:0xc390f44,0xc721290:0xc4e1268,
        }
    if n66:
        mapping={
            0xc342c94:0xc394420,0xc33822c:0xc3903dc,0xc33d7c4:0xc3935e6,
            0xc33dc8e:0xc39361e,0xc33d550:0xc39343c,0xc33dca6:0xc393660,
            0xc33dc2c:0xc39227c,0xc349796:0xc15f7fa,0xc33d5a4:0xc3915ec,
            0xc3513e8:0xc16ae70,0xc34cd2c:0xc16a414,0xc349538:0xc15f0b8,
            0xc34d58c:0xc13b1cc,0xc33e96c:0xc3920b2,0xc351724:0xc16ae70,
            0xc350d10:0xc16adbc,0xc3ac8b8:0xc28ab90,0xc3ac8f0:0xc28b8d0,
            0xc721100:0xc534998,0xc721458:0xc534d20,0xc350474:0xc1658a4,
            0xc34fdfc:0xc16afd4,0xc6e2168:0xc44c848,0xc8f38b0:0xc4f5960,
            0xc8f379c:0xc448820,0xc535740:0xc2b55e0,
            0xc8ca364:0xc391030,0xc338348:0xc390b84,0xc721290:0xc534bd0,
        }
    native_addr = address_map(args.target) if o66 else lambda v:v
    if o66:
        mapping = {k:native_addr(v) for k,v in mapping.items()}
    def native(p):return mapping[p] if (old or compact) and p<0x20000000 else p
    calendar_list=0x2006ea70 if n66 else native_addr(0x20082888) if o66 else 0x200a1e98 if n67 else 0x200852d4 if old else 0x20085330
    calendar_context=0x20084e58 if old else 0x20084ec4
    image = args.image.read_bytes()
    assert hashlib.sha256(image).hexdigest() == expected, 'Wrong firmware image'
    m = Machine(image, initialize_data=False,flash=0xc100000 if n66 else 0xc0a0000 if o66 else 0xc080000 if n67 else 0xc0c0000)
    objects = ROOT/'build'/args.target/'module'
    with tempfile.TemporaryDirectory(prefix='q66-storage-') as tmp:
        tmp = Path(tmp)
        source = tmp/'seams.c'
        source.write_text(SEAMS)
        subprocess.run(['clang', '--target=arm-none-eabi', '-mcpu=cortex-m33',
            '-mthumb', '-mfloat-abi=soft', '-ffreestanding', '-fno-builtin',
            '-ffunction-sections', '-fdata-sections', '-Os', '-Wall', '-Wextra', '-Werror',
            '-I'+str(ROOT/'features/phone_sync/protocol'),
            '-c', str(source), '-o', str(tmp/'seams.o')], check=True)
        stems = ['aeabi_mem', 'softfp', 'unqlite_port', 'calendar_store',
                 'chaos_connect', 'chaos_files', 'chaos_io', 'calendar_reload', 'course_table']
        selected = [str(next(objects.glob('*-'+s+'.o'))) for s in stems]
        elf = tmp/'probe.elf'
        subprocess.run([shutil.which('ld.lld') or '/opt/homebrew/bin/ld.lld',
            '-Ttext=0x10000000', '--gc-sections', '--entry=cal_sync_batch',
            '--undefined=cal_load', '--undefined=cal_append', '--undefined=cal_last_error',
            '--undefined=probe_dispatch', '--undefined=cc_io_rename',
            '--undefined=cal_replace', '--undefined=tt_course_settings_save',
            *selected, str(objects/'unqlite.trimmed.o'), str(tmp/'seams.o'),
            '-o', str(elf)], check=True)
        with elf.open('rb') as f:
            e = ELFFile(f)
            pages = set()
            for s in e.iter_segments():
                if s['p_type'] == 'PT_LOAD':
                    pages.update(range(s['p_vaddr'] & ~4095,
                        (s['p_vaddr']+s['p_memsz']+4095) & ~4095, 4096))
            for page in pages:
                m.u.mem_map(page, 4096)
            for s in e.iter_segments():
                if s['p_type'] == 'PT_LOAD' and s['p_filesz']:
                    m.u.mem_write(s['p_vaddr'], s.data())
            syms = {s.name: s['st_value'] for s in e.get_section_by_name('.symtab').iter_symbols() if s.name}

    def word(p): return struct.unpack('<I', m.u.mem_read(p, 4))[0]
    def reg(u, n): return u.reg_read((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)[n])
    def cstr(p):
        b = bytearray()
        while m.u.mem_read(p, 1)[0]:
            b.append(m.u.mem_read(p, 1)[0]); p += 1
        return b.decode()
    files, fds, offsets = {}, {}, {}
    allocations, released = {}, []
    fail_node = [0]
    fail_write = [False]
    fail_read = [False]
    heap = 0x20100000
    errno = 0x20070000
    def err(n): m.put(errno, n); return 0xffffffff
    def malloc(u):
        nonlocal heap
        n = reg(u, 0)
        if fail_node[0] and n == (56 if compact else 64):
            fail_node[0] -= 1
            if not fail_node[0]: return 0
        p = heap; heap += (n+7) & ~7
        allocations[p] = n
        assert heap < 0x201f0000, 'Probe heap exhausted'
        m.u.mem_write(p, bytes(n)); return p
    def free(u):
        p = reg(u, 0)
        if p:
            assert p in allocations and p not in released, ('invalid free', hex(p))
            released.append(p)
        return 0
    def realloc(u):
        p, n = reg(u, 0), reg(u, 1)
        u.reg_write(UC_ARM_REG_R0, n)
        q = malloc(u)
        if p:
            m.u.mem_write(q, bytes(m.u.mem_read(p, min(allocations[p], n))))
            u.reg_write(UC_ARM_REG_R0, p); free(u)
        return q
    def memcpy(u):
        p, q, n = (reg(u, i) for i in range(3))
        if n: m.u.mem_write(p, bytes(m.u.mem_read(q, n)))
        return p
    def memset(u):
        p, v, n = (reg(u, i) for i in range(3))
        if n: m.u.mem_write(p, bytes([v & 255])*n)
        return p
    def openf(u):
        p = cstr(reg(u, 0)); flags = reg(u, 1)
        if p not in files:
            if not flags & 4: return err(2)
            files[p] = bytearray()
        if flags & 32: files[p] = bytearray()
        fd = max([2, *fds])+1; fds[fd] = p; offsets[fd] = 0; return fd
    def readf(u):
        if fail_read[0]: return err(5)
        fd, p, n = (reg(u, i) for i in range(3))
        if fd not in fds: return err(9)
        b = files[fds[fd]][offsets[fd]:offsets[fd]+n]; offsets[fd] += len(b)
        if b: m.u.mem_write(p, bytes(b))
        return len(b)
    def writef(u):
        if fail_write[0]: return err(5)
        fd, p, n = (reg(u, i) for i in range(3))
        if fd not in fds: return err(9)
        b = files[fds[fd]]; at = offsets[fd]
        if len(b) < at+n: b.extend(bytes(at+n-len(b)))
        b[at:at+n] = m.u.mem_read(p, n); offsets[fd] += n; return n
    def seek(u):
        fd = reg(u, 0); off = reg(u, 2) | (reg(u, 3) << 32)
        if off >> 63: off -= 1 << 64
        whence = word(u.reg_read(UC_ARM_REG_SP))
        if fd not in fds: u.reg_write(UC_ARM_REG_R1, 0xffffffff); return err(9)
        at = off+(len(files[fds[fd]]) if whence == 2 else offsets[fd] if whence == 1 else 0)
        assert at >= 0; offsets[fd] = at; u.reg_write(UC_ARM_REG_R1, at >> 32); return at & 0xffffffff
    def close(u):
        fd = reg(u, 0); fds.pop(fd); offsets.pop(fd); return 0
    def unlink(u):
        p = cstr(reg(u, 0))
        if p not in files: return err(2)
        del files[p]; return 0
    def stat(p, out, negative=False):
        if p not in files: return 0xfffffffe if negative else err(2)
        b = bytearray(104); struct.pack_into('<I', b, 8, 0x8000)
        struct.pack_into('<q', b, 24 if compact else 32, len(files[p])); m.u.mem_write(out, bytes(b)); return 0
    def clock(u): m.u.mem_write(reg(u, 1), struct.pack('<qii', 1796083200, 0, 0)); return 0
    # Exact q66 seams only: accidental p67 bindings execute garbage and fail.
    for address, fn in [(0xc342c94, openf), (0xc33822c, close), (0xc33d7c4, readf),
        (0xc33dc8e, writef), (0xc33d550, seek), (0xc33dca6, lambda u: 0),
        (0xc33dc2c, unlink), (0xc349796, unlink), (0xc33d5a4, lambda u: 0),
        (0xc3513e8, malloc), (0xc34cd2c, free),
        (0xc349538, lambda u: errno), (0xc34d58c, clock),
        (0xc33e96c, lambda u: stat(cstr(reg(u, 0)), reg(u, 1)))]:
        if not (o66 and address==0xc33e96c):
            m.hooks[native(address)] = fn

    # Run native nanopb, doubly linked list creation/clear and reminder model.
    # Replace allocator/time/RTC and UI delivery, not cache handling itself.
    for a, fn in [(0xc351724, malloc), (0xc350d10, realloc), (0xc3ac8b8, malloc),
                  (0xc3ac8f0, free), (0xc721100, memcpy), *([] if old or compact else [(0xc9119a4, memcpy)]),
                  (0xc721458, memset), (0xc350474, lambda u: 0)]:
        m.hooks[native(a)] = fn
    if o66:
        m.hooks[native_addr(0xc2d9ee6)]=malloc
    def timeval(u):
        m.u.mem_write(reg(u, 0), struct.pack('<qq', 1796080000, 0)); return 0
    def localtime(u):
        p = reg(u, 1); m.u.mem_write(p, bytes(52)); return p
    scheduled, cancelled, notifications = [], [], []
    def schedule(u):
        p = reg(u, 0); item = word(p+44)
        scheduled.append((item, cstr(word(item)), word(item+12), word(item+24)))
        u.reg_write(UC_ARM_REG_R1, 0); return 6+len(scheduled)
    def cancel(u): cancelled.append(reg(u, 0)); return 0
    def model_notify(u):
        assert (cstr(reg(u, 0)), cstr(reg(u, 1))) == ('com.xiaomi.miwear.calendar', 'cal_calendar_data')
        notifications.append('model'); return 0
    def topic_notify(u):
        assert (reg(u, 0), reg(u, 1), reg(u, 2)) == (0x001b0001, 0, 1)
        notifications.append('topic'); return 0
    m.put(calendar_list, 48 if compact else 56, 0, 0)
    m.put(calendar_context+28, 0x20072000); m.put(0x20072000+0xbc, 0x20017301)
    for a, fn in [* ([] if compact else [(0xc34d50c, timeval)]), (0xc34fdfc, localtime), (0xc6e2168, schedule),
                  (0xc8f38b0, cancel), (0x20017300, model_notify),
                  (0xc8f379c, topic_notify),
                  (0xc535740, lambda u: notifications.append('ui') or 0)]:
        m.hooks[native(a)] = fn

    # Leave native rename unhooked; emulate only inode/mount dependencies.
    inode, ops = 0x20071000, 0x20071100
    m.u.mem_write(inode+14, struct.pack('<H', 3)); m.put(inode+16, ops)
    m.put(ops+(0x5c if o66 else 0x58 if n67 or n66 else 0x64), 0x20017201, 0x20017211)
    def find(u):
        p = reg(u, 0); m.put(p+4, inode); m.put(p+16, word(p)); m.put(p+20, 0); return 0
    renames = []
    def rename(u):
        assert reg(u, 0) == inode
        a, b = cstr(reg(u, 1)), cstr(reg(u, 2)); renames.append((a, b))
        if a not in files: return 0xfffffffe
        files[b] = files.pop(a); return 0
    m.hooks[native(0xc8ca364)] = find
    m.hooks[native(0xc338348)] = lambda u: 0
    m.hooks[native(0xc721290)] = lambda u: (cstr(reg(u, 0)) > cstr(reg(u, 1))) - (cstr(reg(u, 0)) < cstr(reg(u, 1)))
    m.hooks[0x20017200] = rename
    m.hooks[0x20017210] = lambda u: stat(cstr(reg(u, 1)), reg(u, 2), True)
    stacktop = 0x20060000; lowest = [stacktop]
    def stack(u, a, n, d): lowest[0] = min(lowest[0], u.reg_read(UC_ARM_REG_SP))
    m.u.hook_add(UC_HOOK_CODE, stack)
    def call(name, *args):
        address = syms[name] if isinstance(name, str) else name
        for r, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), (*args, 0, 0, 0, 0)):
            m.u.reg_write(r, v)
        m.u.reg_write(UC_ARM_REG_SP, stacktop); m.u.reg_write(UC_ARM_REG_LR, RETURN | 1)
        try: m.u.emu_start(address | 1, RETURN, count=10000000)
        except Exception:
            print('ARM PC',hex(m.u.reg_read(UC_ARM_REG_PC)),'LR',hex(m.u.reg_read(UC_ARM_REG_LR)))
            raise
        assert m.u.reg_read(UC_ARM_REG_PC) == RETURN, f'{name}: instruction budget'
        r = m.u.reg_read(UC_ARM_REG_R0); return r if r < 0x80000000 else r-(1 << 32)

    # Old mislabeled symlink returns ENOSYS on a mounted filesystem.
    a, b = 0x20064000, 0x20064100
    m.u.mem_write(a, b'/data/old.part\0'); m.u.mem_write(b, b'/data/new\0')
    files['/data/old.part'] = bytearray(b'keep contents')
    if not old and not compact:
        assert call(0xc33dce1, a, b) == -1 and word(errno) == 38
        assert not renames and '/data/old.part' in files
    assert call('cc_io_rename', a, b) == 0
    assert bytes(files['/data/new']) == b'keep contents' and '/data/old.part' not in files
    print('PASS production binding executes native mount rename')

    def request(op, payload=b''):
        wire = frame(op, payload=payload); p = 0x20066000; m.u.mem_write(p, wire)
        before = word(syms['probe_replies'])
        assert call('probe_dispatch', p, len(wire)) == 0
        assert word(syms['probe_replies']) == before+1
        assert word(syms['probe_op']) == op
        assert word(syms['probe_status']) == 0, (hex(op), word(syms['probe_status']))
    target = '/data/timetable/courses.json'
    data = '{"name":"课程表","courses":[]}'.encode()
    files[target] = bytearray(b'previous')
    request(1)
    request(0x20, path(target)+struct.pack('<IB', len(data), 1))
    request(0x21, struct.pack('<I', 0)+data)
    assert files[target] == b'previous', 'Upload published before COMMIT'
    request(0x22, struct.pack('<I', zlib.crc32(data)))
    assert files[target] == data and word(syms['probe_commits']) == 1
    assert not any(p.endswith('.part') for p in files)
    print('PASS production HELLO / OPEN_WRITE / WRITE / COMMIT preserves and replaces exact JSON bytes')

    import json
    original={'name':'keep','courses':[],'settings':{'sameLength':False,'perPeriodMinutes':[40,50],'themeId':'ink','reminderMinutes':20,'unknown':'keep'}}
    files[target]=bytearray(json.dumps(original).encode())
    prefs=0x20067000
    m.u.mem_write(prefs,struct.pack('<10H4B',0,5,10,0,0,0,0,0,0,0,3,1,1,1))
    assert call('tt_course_settings_save',prefs)==0
    saved=json.loads(bytes(files[target]));assert saved['name']=='keep'
    assert saved['settings']['sameLength'] is False and saved['settings']['unknown']=='keep'
    assert saved['settings']['reminderTimes']==[0,5,10]
    assert saved['settings']['alarmOn'] and saved['settings']['countdownOn']
    old=bytes(files[target]);fail_write[0]=True
    assert call('tt_course_settings_save',prefs)!=0 and bytes(files[target])==old
    fail_write[0]=False
    fail_read[0]=True
    assert call('tt_course_settings_save',prefs)!=0 and bytes(files[target])==old
    fail_read[0]=False
    print('PASS settings save preserves unrelated JSON settings and atomically publishes all options; read/write failures preserve prior file')

    def item(title, start):
        b = bytearray(192); title = title.encode(); b[:len(title)] = title
        struct.pack_into('<II', b, 112, start, start+3600)
        struct.pack_into('<10H4B',b,166,0,5,10,0,0,0,0,0,0,0,3,1,1,1);b[190]=1
        return bytes(b)
    entries = [item('First class', 1796083200), item('第二节课', 1796090400)]
    p, out = 0x20068000, 0x20069000
    m.u.mem_write(p, b''.join(entries))
    assert call('cal_sync_batch', p, 2) == 0 and call('cal_last_error') == 0
    def cache():
        result = []; node = word(calendar_list+4)
        while node:
            assert len(result) < 64
            result.append((cstr(word(node)), word(node+12), word(node+16)))
            node = word(node+(52 if compact else 60))
        return result
    assert cache() == [('First class', 1796083200, 1796086800), ('第二节课', 1796090400, 1796094000)]
    expected_notify=['topic','ui'] if compact else ['model','topic','ui']
    assert len(scheduled) == 2 and notifications == expected_notify, (scheduled, notifications)
    assert call('cal_load', out, 4) == 2
    assert bytes(m.u.mem_read(out, 384)) == b''.join(entries)
    third = item('Append', 1796097600); m.u.mem_write(p, third)
    assert call('cal_append', p) == 0
    assert call('cal_load', out, 4) == 3
    assert bytes(m.u.mem_read(out, 576)) == b''.join([*entries, third])
    assert cache()[-1] == ('Append', 1796097600, 1796101200)
    assert len(cache()) == 3 and len(cancelled) == 2
    assert notifications == expected_notify*2
    assert len(files['/data/app/calendar/calendar.db']) > 0 and not fds
    # Malformed PB and allocation failure keep the old cache and publish nothing.
    old_cache, old_notify = cache(), list(notifications)
    m.u.mem_write(p, b'\x0a\xff')
    assert call('tt_platform_calendar_reload', p, 2) == -1
    assert cache() == old_cache and notifications == old_notify
    fail_node[0] = 2
    m.u.mem_write(p, b''.join(entries))
    assert call('cal_sync_batch', p, 2) == -5 and call('cal_last_error') == -31
    assert cache() == old_cache and notifications == old_notify
    assert word(syms['calendar_refresh_failures']) == 1
    fail_node[0] = 0
    # Repeated replacement and an empty table remove stale nodes/reminders.
    m.u.mem_write(p, entries[0])
    assert call('cal_sync_batch', p, 1) == 0 and len(cache()) == 1
    assert call('cal_replace', p, 1796083200, 0) == 0 and cache() == []
    assert notifications == expected_notify*4
    assert call('cal_sync_batch', p, 0) == 0 and cache() == []
    assert notifications == expected_notify*5
    assert word(syms['calendar_notices']) == 5
    old_notify = list(notifications)
    fail_write[0] = True
    assert call('cal_sync_batch', p, 1) == -1
    assert cache() == [] and notifications == old_notify
    assert word(syms['calendar_notices']) == 5
    assert word(syms['calendar_failures']) == 1
    fail_write[0] = False
    print('PASS DB roundtrip retains reminderTimes/alarm/countdown extension; stock PB accepts extension, cache/reminders/UI refresh and failure preserves cache')
    print(f'PASS production UnQLite create / batch / append / reopen / readback; peak stack {stacktop-lowest[0]} bytes')


if __name__ == '__main__':
    main()
