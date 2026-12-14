"""Execute only the pinned guest's JNI_OnLoad under a host ARM emulator.

All external calls other than the two inspected libc/log calls and three
JNI registration callbacks fail the test. No gameplay or file/network
access occurs. Requires Unicorn in the project-local build/python_deps.
"""
import io
import json
import struct
import sys
import zipfile
from pathlib import Path
from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection
from inspect_guest import ROOT, get_apk, sha, SO_SHA

sys.path.insert(0,str(ROOT/"build/python_deps"))
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC

BASE=0x98000000
STUB=0x10000000
VM=0x11000000
STACK=0x12000000
STOP=STUB+0xfffc

def main():
    with zipfile.ZipFile(io.BytesIO(get_apk(ROOT/"Game Files for PSVA.zip"))) as z:
        so=z.read("lib/armeabi/libjirobiodg.so")
    assert sha(so)==SO_SHA
    elf=ELFFile(io.BytesIO(so))
    cpu=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    for start,size in [(BASE,0x80000),(STUB,0x10000),(VM,0x10000),(STACK,0x10000)]:
        cpu.mem_map(start,size)
    for p in elf.iter_segments():
        if p["p_type"]=="PT_LOAD":
            cpu.mem_write(BASE+p["p_vaddr"],p.data())
    def read32(addr): return struct.unpack("<I",cpu.mem_read(addr,4))[0]
    def write32(addr,v): cpu.mem_write(addr,struct.pack("<I",v&0xffffffff))
    def text(addr):
        data=bytearray()
        for i in range(4096):
            c=cpu.mem_read(addr+i,1)
            if c==b"\0": return data.decode("ascii")
            data.extend(c)
        raise ValueError("Unterminated guest string")
    stubs={}
    def stub(name):
        if name in stubs:return stubs[name]
        a=STUB+len(stubs)*4
        stubs[name]=a
        cpu.mem_write(a,b"\x1e\xff\x2f\xe1") # ARM bx lr
        return a
    syms=elf.get_section_by_name(".dynsym")
    for section in elf.iter_sections():
        if not isinstance(section,RelocationSection):continue
        for r in section.iter_relocations():
            addr=BASE+r["r_offset"]
            typ=r["r_info_type"]
            s=syms.get_symbol(r["r_info_sym"])
            if typ==23: value=BASE+read32(addr)
            elif typ in (2,22,21):
                symbol=stub(s.name) if s["st_shndx"]=="SHN_UNDEF" else BASE+s["st_value"]
                value=symbol+(read32(addr) if typ==2 else 0)
            else:raise ValueError(f"Unknown relocation {typ}")
            write32(addr,value)
    # JNI objects are pointers to vtables (32-bit ABI).
    vm,env,vm_table,env_table=VM,VM+4,VM+0x100,VM+0x200
    write32(vm,vm_table); write32(env,env_table)
    write32(vm_table+6*4,stub("GetEnv"))
    write32(env_table+6*4,stub("FindClass"))
    write32(env_table+215*4,stub("RegisterNatives"))
    classes={}; registered=[]; events=[]
    by_address={v:k for k,v in stubs.items()}
    def hook(uc,addr,size,_):
        if addr==STOP:
            uc.emu_stop();return
        name=by_address.get(addr)
        if not name:return
        args=[uc.reg_read(reg) for reg in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3)]
        events.append(name)
        if name=="memcpy":
            uc.mem_write(args[0],bytes(uc.mem_read(args[1],args[2]))); result=args[0]
        elif name=="__android_log_print":
            result=0
        elif name=="GetEnv":
            assert args[0]==vm and args[2]==0x10002
            write32(args[1],env);result=0
        elif name=="FindClass":
            assert args[0]==env
            owner=text(args[1])
            result=VM+0x1000+4*len(classes)
            classes[result]=owner
        elif name=="RegisterNatives":
            assert args[0]==env and args[1] in classes
            for i in range(args[3]):
                p=args[2]+i*12
                registered.append(dict(owner=classes[args[1]],name=text(read32(p)),
                    signature=text(read32(p+4)),offset=hex(read32(p+8)-BASE)))
            result=0
        else:
            raise RuntimeError(f"Unexpected JNI_OnLoad import {name}")
        uc.reg_write(UC_ARM_REG_R0,result)
    cpu.hook_add(UC_HOOK_CODE,hook)
    cpu.reg_write(UC_ARM_REG_SP,STACK+0xfff0)
    cpu.reg_write(UC_ARM_REG_LR,STOP)
    cpu.reg_write(UC_ARM_REG_R0,vm)
    cpu.reg_write(UC_ARM_REG_R1,0)
    cpu.emu_start(BASE+0x238ed,STOP+4,count=100000)
    version=cpu.reg_read(UC_ARM_REG_R0)
    inventory=json.loads((ROOT/"analysis/airplay_inventory.json").read_text())
    expected=[dict(owner=c["name"],**n) for c in inventory["native_classes"] for n in c["natives"]]
    assert version==0x10002
    assert registered==expected,(registered,expected)
    report=dict(jni_version=hex(version),classes=len(classes),registered=registered,events=events)
    (ROOT/"analysis/jni_oracle.json").write_text(json.dumps(report,indent=2)+"\n")
    print("JNI_OnLoad ARM oracle:",hex(version),len(classes),"classes,",len(registered),"methods")
    print("Exact metadata match; external calls:",events)
if __name__=="__main__":main()
