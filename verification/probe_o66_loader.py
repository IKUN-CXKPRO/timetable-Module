#!/usr/bin/env python3
"""Execute production O66 stage1 -> bootstrap -> ELF relocations -> constructor.

Native register_driver instructions execute. MPU/cache operations and MMIO banks,
heap, mounted files and inode reservation are explicit seams, not real hardware.
"""
import argparse
from collections import deque
import hashlib
from pathlib import Path
import struct
import tomllib

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import *
from phone_sync.machine import Machine, RETURN
from o66_addresses import address_map

ROOT = Path(__file__).resolve().parents[1]


def run(target, image, wrong_version=False, cancel_phase=None, corrupt=False):
    profile = tomllib.loads((ROOT/'firmwares'/target/'profile.toml').read_text())
    assert hashlib.sha256(image).hexdigest() == profile['firmware_sha256']
    p = profile['loader']
    a = address_map(target)
    m = Machine(image, False, flash=0xc100000 if target.startswith('n66-') else 0xc0a0000,cpu=UC_CPU_ARM_CORTEX_M33)
    u = m.u
    u.mem_map(0x3c330000, 0xcc0000)
    u.mem_map(0xe000e000, 0x2000)
    u.mem_map(0x07ffa000, 0x4000)
    source, dest, end = struct.unpack_from('<3I', image, 0x70)
    u.mem_write(dest, image[source-(0x2c100000 if target.startswith('n66-') else 0x2c0a0000):source-(0x2c100000 if target.startswith('n66-') else 0x2c0a0000)+end-dest])
    module_name = f"timetable-{profile['device']}-{profile['firmware_version']}.elf"
    out = ROOT/'build'/target
    files = {
        '/data/timetable/bootstrap.bin': (out/'bootstrap/bootstrap.bin').read_bytes(),
        '/data/timetable/'+module_name: (out/module_name).read_bytes(),
    }
    if corrupt:
        path='/data/timetable/'+module_name
        files[path]=files[path][:-1]+bytes([files[path][-1]^1])
    cooperative = p.get('cooperative_load',False)
    code, mailbox = 0x20100000, 0x20110000
    stage = bytearray((out/'o66_stage1/stage1.bin').read_bytes())
    struct.pack_into('<I', stage, 8, mailbox)
    u.mem_write(code, bytes(stage))
    for addr, value in [(p['kmem_slot'], p['kmem_begin']),
                        (p['umem_slot'], p['umem_descriptor']),
                        (p['mpu_type_addr'], 5), (p['mair0_addr'], p['mair0_expected']),
                        (p['icache_ctrl'], 1), (p['dcache_ctrl'], 1),
                        (p['mpu_bitmap'], 15), (p['mpu_rnr'], 2)]:
        m.put(addr, value)
    if wrong_version:
        u.mem_write(p['fw_version_addr'], b'0.0.00\n')
    banks = [[0, 0] for _ in range(8)]
    banks[0] = [0x0c0a0006, 0x0c7ffff3]
    selector = [2]

    def mmio_read(uc, access, addr, size, value, data):
        if addr in (p['mpu_rbar'], p['mpu_rlar']):
            m.put(addr, banks[selector[0]][int(addr == p['mpu_rlar'])])

    def mmio_write(uc, access, addr, size, value, data):
        if addr == p['mpu_rnr']:
            selector[0] = value
        elif addr in (p['mpu_rbar'], p['mpu_rlar']):
            banks[selector[0]][int(addr == p['mpu_rlar'])] = value

    u.hook_add(UC_HOOK_MEM_READ, mmio_read)
    u.hook_add(UC_HOOK_MEM_WRITE, mmio_write)
    def r(uc, n):
        return uc.reg_read((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)[n])
    def word(addr): return struct.unpack('<I', u.mem_read(addr, 4))[0]
    def string(addr):
        return bytes(u.mem_read(addr, 160)).split(b'\0', 1)[0].decode()
    resident_begin = max(0x3c400000, (p['mem_data_begin']+0x10000+31)&~31)
    heap = [resident_begin]
    allocations, freed, fds, opened = {}, set(), {}, []

    def allocate(uc):
        assert (r(uc, 0), r(uc, 1)) == (p['umem_descriptor'], 32)
        at = heap[0]; size = r(uc, 2)
        heap[0] += (size+31)&~31
        assert heap[0] < p['mem_data_end']
        allocations[at] = size
        return at

    def kmalloc(uc):
        allocations[0x20120003] = r(uc, 0)
        return 0x20120003

    def free(uc):
        ptr = r(uc, 0)
        assert ptr in allocations and ptr not in freed, hex(ptr)
        freed.add(ptr)
        return 0

    def info(uc):
        assert r(uc, 1) in (p['umem_descriptor'], p['kmem_begin'])
        m.put(r(uc, 0), 0, 0, 0, 0x100000, 0, 0, 0)
        return 0

    def open_file(uc):
        path = string(r(uc, 0)); opened.append(path)
        if path == '/dev/timetable': return 0xffffffff
        assert path in files, path
        fd = max([2, *fds])+1; fds[fd] = [path, 0]
        return fd

    def read_file(uc):
        path, at = fds[r(uc, 0)]
        data = files[path][at:at+min(r(uc, 2), 4096)]
        if data: u.mem_write(r(uc, 1), data)
        fds[r(uc, 0)][1] += len(data)
        return len(data)

    def seek_file(uc):
        fd, low, high = r(uc,0), r(uc,2), uc.reg_read(UC_ARM_REG_R3)
        whence = word(uc.reg_read(UC_ARM_REG_SP))
        assert high == 0 and whence in (0, 2)
        position = low + (len(files[fds[fd][0]]) if whence == 2 else 0)
        fds[fd][1] = position
        uc.reg_write(UC_ARM_REG_R1, 0)
        return position

    def close_file(uc):
        del fds[r(uc, 0)]
        return 0

    def memset(uc):
        u.mem_write(r(uc, 0), bytes([r(uc, 1)&255])*r(uc, 2))
        return r(uc, 0)

    inode, reservations = 0x20071000, []
    def reserve(uc):
        assert string(r(uc, 0)) == '/dev/timetable'
        m.put(r(uc, 1), inode); reservations.append(inode)
        return 0

    m.hooks.update({p['fw_memalign']&~1: allocate, p['kmem_malloc']&~1: kmalloc,
                    p['fw_free']&~1: free, p['kmem_free']&~1: free,
                    p['fw_mallinfo']&~1: info, p['fw_open']&~1: open_file,
                    p['fw_read']&~1: read_file, p['fw_close']&~1: close_file,
                    a(0xc4e10a8): memset, a(0xc390e10): lambda uc: 0,
                    a(0xc390b2c): lambda uc: 0, a(0xc529218): reserve})
    if cooperative:m.hooks[p['fw_lseek']&~1]=seek_file
    def mpu_alloc(uc):
        bitmap=word(p['mpu_bitmap'])
        region=next(i for i in range(8) if not bitmap&(1<<i))
        m.put(p['mpu_bitmap'],bitmap|(1<<region));return region
    def mpu_config(uc):
        region,base,size=r(uc,0),r(uc,1),r(uc,2)
        banks[region]=[base|6,((base+size-1)&~31)|3];return 0
    def mpu_release(uc):
        m.put(p['mpu_bitmap'],word(p['mpu_bitmap'])&~(1<<r(uc,0)));return 0
    m.hooks.update({p['mpu_allocate']&~1:mpu_alloc,p['mpu_configure']&~1:mpu_config,
                    p['mpu_release']&~1:mpu_release,
                    p['cache_d_clean']&~1:lambda uc:0,p['cache_barrier']&~1:lambda uc:0,
                    p['cache_i_invalidate']&~1:lambda uc:0})
    trace = deque(maxlen=16)
    count=[0]; peak=0; phases=set(); cancelled=False
    def observe(uc,addr,size,data):trace.append(addr);count[0]+=1
    u.hook_add(UC_HOOK_CODE,observe)
    for step in range(2049):
        count[0]=0
        u.reg_write(UC_ARM_REG_XPSR,0x01000000)
        u.reg_write(UC_ARM_REG_SP,0x20060000);u.reg_write(UC_ARM_REG_LR,RETURN|1)
        try:u.emu_start(code|1,RETURN,count=600000 if cooperative else 40000000)
        except Exception:
            print('ARM trace',[hex(addr)for addr in trace]);raise
        assert u.reg_read(UC_ARM_REG_PC)==RETURN,('slice exceeded UI budget',step,list(map(hex,trace)))
        peak=max(peak,count[0]);result=word(mailbox)
        assert not fds, 'file descriptor crossed exec/task boundary'
        if result!=1:break
        assert cooperative
        phase=word(mailbox+36);phases.add(phase)
        assert word(mailbox+16)!=0 and word(mailbox+32)!=0,'pending state was freed'
        if phase==cancel_phase:
            m.put(mailbox+48,1);cancelled=True
    else:raise AssertionError('loader did not finish')
    if cancelled:
        assert result==((-609)&0xffffffff),result
        assert not reservations and not(set(allocations)-freed)
        assert word(p['mpu_bitmap'])==15 and selector[0]==2
        assert not any(word(mailbox+4*i)for i in range(3,9))
        return
    if cooperative and not wrong_version:
        assert result == 0, (hex(result), step, phases, list(map(hex,trace)))
        assert phases=={1,2,3,4} and step>100,(phases,step)
        print(f'PASS bounded slices: {step+1} returns to UI, peak {peak} ARM instructions/exec')
    if wrong_version:
        assert result == (-602)&0xffffffff and not allocations and not opened
        return
    assert result == 0, (result, list(map(hex, trace)))
    assert len(reservations) == 1 and word(inode+16) != 0 and word(inode+(28 if target.startswith('n66-') else 24)) == 0
    assert not fds and all(path in opened for path in files)
    assert 0x20120003 in freed
    resident = set(allocations)-freed
    assert len(resident) == 1 and next(iter(resident)) >= resident_begin
    assert word(p['mpu_bitmap']) == 0x2f and selector[0] == 2
    assert banks[4][1] == 0 and banks[5][1]&1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--target', choices=['o66-3.1.28', 'o66-3.1.33', 'n66-3.1.35'], required=True)
    parser.add_argument('image', type=Path)
    args = parser.parse_args()
    image = args.image.read_bytes()
    run(args.target, image)
    run(args.target, image, wrong_version=True)
    p=tomllib.loads((ROOT/'firmwares'/args.target/'profile.toml').read_text())['loader']
    if p.get('cooperative_load'):
        run(args.target,image,corrupt=True)
        for phase in (1,2,3,4):run(args.target,image,cancel_phase=phase)
        print('PASS non-loaded ELF tail change does not trigger CRC rejection; cancellation releases allocations/MPU leases in all four phases')
    print(f'PASS {args.target}: production stage1/bootstrap/ELF relocations/constructor, native driver registration, temporary heap/MPU cleanup, retained resident region, wrong-version rejection')
    print('MPU/cache, MMIO, VFS, heap and inode reservation are seams; no device injection claim.')


if __name__ == '__main__': main()
