# Derived from Chaos-Module probe_honeycomb_abi.py, AGPL-3.0-only.
import struct
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE
from unicorn.arm_const import *
FLASH=0x0C0C0000; DATA=0x2C0C0000; RETURN=0x2001F000
class Machine:
    def __init__(self, image, initialize_data=True, flash=FLASH, cpu=None):
        self.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
        if cpu is not None:self.u.ctl_set_cpu_model(cpu)
        for base in (flash,flash+0x20000000):
            self.u.mem_map(base,(len(image)+4095)&~4095); self.u.mem_write(base,image)
        self.u.mem_map(0x20000000,0x200000)
        for table,alias in (((0xAA8,0x1FE00000),(0xB20,0x20000000)) if initialize_data else ()):
            source,destination,end=struct.unpack_from('<3I',image,table)
            start=destination-alias; length=end-source
            page=start&~4095; size=((start-page+length+4095)&~4095)
            self.u.mem_map(page,size)
            self.u.mem_write(start,image[source-DATA:end-DATA])
        self.hooks={};self.calls=[]
        self.u.hook_add(UC_HOOK_CODE,self.hook)
    def hook(self,u,address,size,data):
        if address==RETURN:u.emu_stop()
        if address in self.hooks:
            self.calls.append((address,u.reg_read(UC_ARM_REG_R0),u.reg_read(UC_ARM_REG_R1)))
            callback=self.hooks[address]
            if callable(callback):
                result=callback(u)
                if result is not None:u.reg_write(UC_ARM_REG_R0,result)
            u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
    def put(self,address,*words):self.u.mem_write(address,struct.pack('<'+'I'*len(words),*words))
    def call(self,address,*args):
        for r,v in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),(*args,0,0,0,0)):
            self.u.reg_write(r,v)
        self.u.reg_write(UC_ARM_REG_SP,0x2001E000);self.u.reg_write(UC_ARM_REG_LR,RETURN|1)
        self.u.emu_start(address|1,RETURN,count=50000)
        assert self.u.reg_read(UC_ARM_REG_PC)==RETURN,'instruction budget exhausted'
        return self.u.reg_read(UC_ARM_REG_R0)
