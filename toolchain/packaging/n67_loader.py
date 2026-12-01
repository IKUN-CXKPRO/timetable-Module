"""Build the MC/Canopus N67 owned-Lua stage1 -> stage2 -> ET_REL loader."""
from pathlib import Path
import struct


def resources(root, target, module_elf, module_name, run, find_tool):
    source = root/'loader/watchface/n67'
    output = target.out/'stages'
    output.mkdir(exist_ok=True)
    cc = find_tool(['clang'])
    ld = find_tool(['ld.lld','/opt/homebrew/bin/ld.lld'])
    if not cc or not ld:
        raise SystemExit('N67 stages require clang and ld.lld')
    flags = ['--target=arm-none-eabi','-mcpu=cortex-m33','-mthumb','-mfloat-abi=soft',
             '-ffreestanding','-fPIC','-fno-common','-fno-builtin','-fno-jump-tables',
             '-fno-stack-protector','-fno-unwind-tables','-fno-asynchronous-unwind-tables',
             '-fdata-sections','-ffunction-sections','-Os','-Wall','-Wextra','-Werror',
             '-I'+str(source),'-I'+str(target.directory),
             '-DSUPERVISOR_PATH="/data/timetable/'+module_name+'"']
    objects=[]
    for name in ['stage2.c','canopus_arm_reloc.c','canopus_elf32_loader.c']:
        obj=output/(Path(name).stem+'.o');objects.append(obj)
        run([cc,*flags,f'-DCANOPUS_BAND9_SUPERVISOR_SIZE={module_elf.stat().st_size}',
             '-c',str(source/name),'-o',str(obj)],'编译 N67 stage2 '+name)
    stage2=output/'stage2.bin'
    run([ld,'-static','--gc-sections','--oformat=binary','-T',str(source/'stage2.ld'),
         *map(str,objects),'-o',str(stage2)],'链接 N67 stage2')
    obj=output/'stage1.o'
    run([cc,*flags,f'-DCANOPUS_BAND9_STAGE2_SIZE={stage2.stat().st_size}',
         '-c',str(source/'stage1.c'),'-o',str(obj)],'编译 N67 stage1')
    stage1=output/'stage1.bin'
    run([ld,'-static','--gc-sections','--oformat=binary','-T',str(source/'stage1.ld'),
         str(obj),'-o',str(stage1)],'链接 N67 stage1')
    payload=stage1.read_bytes()
    if not payload or len(payload)>0xe00:
        raise SystemExit('N67 stage1 exceeds its owned bootstrap workspace')
    words=struct.unpack('<'+'I'*((len(payload)+3)//4),payload+bytes((-len(payload))%4))
    table='return {size='+str(len(payload))+',words={'+','.join(hex(w)for w in words)+'}}\n'
    return {'stage1.bin':table.encode(),'stage2.bin':stage2.read_bytes(),
            'loader_profile.bin':(target.directory/'loader_profile.lua').read_bytes()}
