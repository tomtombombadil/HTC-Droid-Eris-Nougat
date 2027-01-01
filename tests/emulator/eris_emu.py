"""Runs a Droid Eris boot image on an emulated ARM1136 with the Eris memory map, HBOOT's tags and simple models
of the interrupt controller, timers, modem mailbox (proc_comm) and display. It checks the boot path and records
every power-rail command and every frame sent to the panel. It is NOT the phone: I2C, SD, USB, Wi-Fi and the modem's
RPC are only stubs."""
import struct, sys, time, collections, faulthandler; faulthandler.dump_traceback_later(int(float(sys.argv[4]))*2+60,exit=True)
from unicorn import *
from unicorn.arm_const import *
img=open(sys.argv[1],'rb').read(); MONO={'mono':1,'dual':0,'none':None}[sys.argv[2]]; PANEL=int(sys.argv[3]); LIMIT=float(sys.argv[4]); OUT=sys.argv[5]
ks,ka,rs,ra,_,_,ta,ps=struct.unpack_from('<8I',img,8); cmd=img[64:576].split(b'\0')[0]
pad=lambda n:(n+ps-1)//ps*ps
kern=img[ps:ps+ks]; rd=img[ps+pad(ks):ps+pad(ks)+rs]
uc=Uc(UC_ARCH_ARM,UC_MODE_ARM); uc.ctl_set_cpu_model(UC_CPU_ARM_1136)
RAM=[(0x10000000,0x8000000)]+([(0x18000000,0x8000000)] if MONO==1 else [(0x20000000,0x8000000)])
for b,n in RAM: uc.mem_map(b,n)
uc.mem_map(0,0x2000000)
uc.mem_write(ka,kern); uc.mem_write(ra,rd)
def tag(t,*w): return struct.pack('<II',2+len(w),t)+struct.pack('<%dI'%len(w),*w)
tags=tag(0x54410001,0,0,0)+tag(0x54410002,0x4000000,0x10000000)+tag(0x54420005,ra,rs)+tag(0x54410007,2)+tag(0x4d534d74,PANEL)
if MONO is not None: tags+=tag(0x4d534d76,MONO)
c=cmd+b' androidboot.serialno=HT9EMU androidboot.baseband=2.42.01.04.27\0'; c+=b'\0'*(-len(c)%4)
tags+=struct.pack('<II',2+len(c)//4,0x54410009)+c+struct.pack('<II',0,0)
uc.mem_write(ta,tags)
# EMU_BAD=N: the boot records (hero_crumb.h) of N starts in a row that never got anywhere, as the modem's resets leave them
import os, zlib
for i in range(int(os.environ.get('EMU_BAD','0'))):
    seq=41+i; r=struct.pack('<4I',0x42524348,3,seq,0)+b'emulated bad start'.ljust(64,b'\0')+b'\0'*16+struct.pack('<3I',0,0,0)
    uc.mem_write(0x79c000+(seq%8)*1024,(r+struct.pack('<I',zlib.crc32(r))).ljust(1024,b'\0'))
S=0x1f00000; uc.mem_write(S+0x14,struct.pack('<I',1))
def smem_item(i,off,data): uc.mem_write(S+208+i*16,struct.pack('<4I',1,off,len(data),0)); uc.mem_write(S+off,data)
smem_item(85,0x23d8,struct.pack('<8I',0,0,0,0x129,0,0,0,0)); smem_item(13,0x3000,b'\0'*2048)
t_ns=[0]; vic_en=[0,0]; vic_pend=[0,0]; vic_sel=[0,0]; gpt=dict(match=0xffffffff,en=0,base=0); reads=[0]
log=collections.Counter(); pcoms=[]; frames=[]; regs={}; mddi_writes=[]
def dgt(): reads[0]+=1; return int(t_ns[0]*19.2e6/1e9)+reads[0]*8 & 0xffffffff
def gptc(): return int(t_ns[0]*32768/1e9)-gpt['base'] & 0xffffffff
NAMES={3:'RESET_CHIP',20:'CLK_ENABLE',21:'CLK_DISABLE',30:'VREG_SWITCH',31:'VREG_LEVEL',37:'GPIO_CFG',44:'VREG_PULLDOWN'}
stop=['']
import subprocess
SYM=sys.argv[6] if len(sys.argv)>6 else None
WFI=[]; CC=[]
# No code hooks (they make the emulator lose its place). The cycle counter, which this CPU model lacks, is
# replaced in memory by IFAR, which nothing else in the kernel reads; WFI becomes a no-op.
if SYM:
    for l in subprocess.run(['arm-linux-gnueabi-objdump','-d',SYM],capture_output=True,text=True).stdout.splitlines():
        f=l.split()
        if 'cr15, cr12, {1}' in l and 'mrc' in l: CC.append((int(f[0][:-1],16),int(f[1],16)))
        if 'cr7, cr0, {4}' in l and 'mcr' in l: WFI.append(int(f[0][:-1],16))
idling=[0]; patched=[0]
lastmem=[None]; memhook=[None]
def onmem(uc,acc,addr,size,val,u): lastmem[0]=(addr,acc in(UC_MEM_WRITE,))
def fsr(va,wr):
    ttb=cprd(2,0,0,0)&~0x3fff
    d=struct.unpack('<I',uc.mem_read(ttb+(va>>20)*4,4))[0]; dom=(d>>5&15)<<4
    if d&3==0: f=5
    elif d&3==2: f=0xd|dom
    else:
        e=struct.unpack('<I',uc.mem_read((d&~0x3ff)+(va>>12&255)*4,4))[0]; f=(7 if e&3==0 else 0xf)|dom
    return f|(0x800 if wr else 0)
def pcom():
    cmd_,st,d1,d2=struct.unpack('<4I',uc.mem_read(S,16)); pcoms.append((t_ns[0]/1e9,cmd_,d1,d2))
    if cmd_==3: stop[0]='RESET_CHIP reason 0x%08x'%d1; uc.emu_stop()
    r=d1
    if cmd_==27: r=128000000
    if cmd_==29: r=1
    uc.mem_write(S,struct.pack('<4I',1,1,r,d2))
# I2C controller with a Melfas touch controller at 0x22 and the MicroP at 0x66; every other address: no answer (NACK)
i2c=dict(dev=None,rd=0,last=0,reg=0,first=0,fifo=None,nack=0,left=0); i2clog=collections.Counter()
MEL={0x01:2,0x08:1,0x09:0x40,0x0a:1,0x0b:0xe0,0x20:0x45,0x21:0x17,0x22:1,0x23:0x0a}
def i2c_get():
    d=i2c['dev']; g=i2c['reg']; i2c['reg']+=1
    if d==0x22: return MEL.get(g,0)
    return {0x29:0x01,0x2a:0x11}.get(g,0)
def i2c_irq(): vic_pend[1]|=1<<2
def i2c_wr(a,v):
    if a!=0xa9900000: return
    if v&0x100:
        d=v>>1&0x7f; i2c.update(dev=d,rd=v&1,first=1,last=0,fifo=None,nack=0 if d in(0x22,0x66) else 1); i2clog[(hex(d),'read' if v&1 else 'write')]+=1
        if v&1 and not i2c['nack']: i2c['fifo']=i2c_get(); i2c['left']=-1
        if i2c['nack'] : i2c['dev']=None
    elif i2c['dev'] is None: pass
    elif i2c['rd']:
        if v&0x200: i2c['left']=1 if i2c['fifo'] is not None else 0
        return
    else:
        if i2c['first']: i2c['reg']=v&0xff; i2c['first']=0
        else:
            if i2c['dev']==0x22: MEL[i2c['reg']]=v&0xff
            i2c['reg']+=1
        if v&0x200: i2c['dev']=None
    i2c_irq()
def i2c_rd(a):
    o=a&0xfff
    if o==8:
        st=(2 if i2c['fifo'] is not None else 0)|(8 if i2c['nack'] else 0)|(0x300 if i2c['dev'] is not None else 0)
        return st
    if o==0xc:
        b=i2c['fifo'] or 0; i2c['fifo']=None
        if i2c['dev'] is not None and i2c['rd']:
            if i2c['left']==0: i2c['dev']=None
            else:
                i2c['fifo']=i2c_get(); i2c_irq()
                if i2c['left']>0: i2c['left']-=1
                if i2c['left']==0: i2c['dev']=None
        return b
    if o==0x10: return 0x300
    return regs.get(a,0)
def rd_cb(uc,off,size,base):
    a=base+off
    if base==0xc0000000:
        r=a&0xfff
        if r in(0,4): return vic_sel[r//4]
        if r in(0x10,0x14): return vic_en[(r-0x10)//4]
        if r==0xd0: return 0
        if r==0xd4:
            for h in range(64):
                if vic_pend[h>>5]>>(h&31)&1 and vic_en[h>>5]>>(h&31)&1: return h
            return 0xffffffff
        return regs.get(a,0)
    if base==0xc0100000:
        r=off&0xffff
        if r==4: return gptc()
        if r==0x14: return dgt()
        return regs.get(a,0)
    if a&~0xfff==0xa9900000: return i2c_rd(a)
    if a==0xa0800100: return 0x40
    if a==0xa0800124: return 0x88
    if a==0xa0800140: return regs.get(a,0)&~2
    if a==0xaa200024: return 4
    if a==0xaa600028: return 0x8063
    if a==0xaa600018: return 0xffffffff
    if a in(0xa9300c00,0xa9300c08): return regs.get(a,(1<<(26-16))|(1<<(25-16)))
    return regs.get(a,0)
def wr_cb(uc,off,size,val,base):
    a=base+off; log[a&~0xfff]+=1
    if a&~0xfff==0xa9900000: return i2c_wr(a,val)
    if base==0xc0000000:
        r=a&0xfff; i=(r>>2)&1
        if r in(0,4): vic_sel[i]=val
        elif r in(0x20,0x24): vic_en[i]&=~val&0xffffffff
        elif r in(0x30,0x34): vic_en[i]|=val
        elif r in(0xb0,0xb4): vic_pend[i]&=~val&0xffffffff
    elif base==0xc0100000:
        r=off&0xffff
        if r==0: gpt['match']=val
        elif r==0xc: gpt['base']=int(t_ns[0]*32768/1e9)
        elif r==8: gpt['en']=val&1
        elif r==0x418: pcom()
    elif a==0xaa600008:
        e=bytes(uc.mem_read(val,32)); n=struct.unpack_from('<H',e,4)[0]; dp=struct.unpack_from('<I',e,6)[0]; reg=struct.unpack_from('<I',e,22)[0]
        mddi_writes.append((t_ns[0]/1e9,reg,bytes(uc.mem_read(dp,min(n,16))).hex()))
    elif a==0xaa210044:
        fb=regs.get(0xaa210188,0); st=regs.get(0xaa21018c,640)
        try: frames.append((t_ns[0]/1e9,regs.get(0xaa210180,0),regs.get(0xaa2101a4,0),bytes(uc.mem_read(fb,st*480)),st))
        except UcError: frames.append((t_ns[0]/1e9,'BAD ADDRESS',hex(fb),b'',st))
        del frames[2:-2]
    regs[a]=val
for b,n in((0xa0000000,0x1000000),(0xa8000000,0x1000000),(0xa9000000,0x1000000),(0xaa000000,0x1000000),(0xac000000,0x1000000),(0xc0000000,0x100000),(0xc0100000,0x100000)):
    uc.mmio_map(b,n,rd_cb,b,wr_cb,b)
bad=[]
def onbad(uc,acc,addr,size,val,u): bad.append((acc,hex(addr),hex(uc.reg_read(UC_ARM_REG_PC)))); return False
uc.hook_add(UC_HOOK_MEM_INVALID,onbad)
intr=[]
def onintr(uc,no,u): intr.append(no); uc.emu_stop()
uc.hook_add(UC_HOOK_INTR,onintr)
VB=0xffff0000
def cpwr(crn,crm,o1,o2,v): uc.reg_write(UC_ARM_REG_CP_REG,(15,0,0,crn,crm,o1,o2,v))
def cprd(crn,crm,o1,o2): return uc.reg_read(UC_ARM_REG_CP_REG,(15,0,0,crn,crm,o1,o2))
def exc(mode,vec,lr):
    p=uc.reg_read(UC_ARM_REG_CPSR); n=(p&~0x3f)|mode|0x80
    uc.reg_write(UC_ARM_REG_CPSR,n); uc.reg_write(UC_ARM_REG_LR,lr); uc.reg_write(UC_ARM_REG_SPSR,p); uc.reg_write(UC_ARM_REG_PC,VB+vec)
uc.reg_write(UC_ARM_REG_CPSR,0xd3); uc.reg_write(UC_ARM_REG_R0,0); uc.reg_write(UC_ARM_REG_R1,2360); uc.reg_write(UC_ARM_REG_R2,ta)
PROF=collections.Counter(); pc=ka; t0=time.time(); err=''; nirq=0; idle=0; last=-1; excs=collections.Counter()
while time.time()-t0<LIMIT and not stop[0]:
    w=time.time(); idling[0]=0
    if not patched[0] and w-t0>30: err='stuck while unpacking the kernel'; break
    if not patched[0] and pc>=0xc0008000 and pc<0xc1000000:
        patched[0]=1
        for a in WFI: uc.mem_write(a-0xc0000000+0x11200000,struct.pack('<I',0xe1a00000))
        if not SYM:     # no vmlinux at hand: find the cycle counter reads in memory
            code=bytes(uc.mem_read(0x11208000,0xa00000))
            for i in range(0,len(code),4):
                x=struct.unpack_from('<I',code,i)[0]
                if x&0xffff0fff==0xee1f0f3c: CC.append((0xc0008000+i,x))
        for a,ins in CC: uc.mem_write(a-0xc0000000+0x11200000,struct.pack('<I',0xee160f50|(ins&0xf000)))
    if patched[0]: cpwr(6,0,0,2,int(t_ns[0]*8.25e6/1e9)&0x7fffffff)
    try: uc.emu_start(pc,0xfffffffc,timeout=3000)
    except UcError as e:
        err='%s pc=0x%08x lr=0x%08x cpsr=0x%x bad=%s'%(e,uc.reg_read(UC_ARM_REG_PC),uc.reg_read(UC_ARM_REG_LR),uc.reg_read(UC_ARM_REG_CPSR),bad[-2:]); break
    pc=uc.reg_read(UC_ARM_REG_PC); t_ns[0]+=int((time.time()-w)*1e9)
    PROF[(pc,uc.reg_read(UC_ARM_REG_LR))]+=1
    if intr:
        no=intr.pop(); intr.clear(); excs[no]+=1
        ps_=uc.reg_read(UC_ARM_REG_CPSR)
        if no==2: exc(0x13,8,pc)
        elif no==1: exc(0x1b,4,pc+4)
        elif no==3: cpwr(5,0,0,1,fsr(pc,0)); exc(0x17,12,pc+4)
        elif no==4:
            hk=uc.hook_add(UC_HOOK_MEM_READ|UC_HOOK_MEM_WRITE,onmem); lastmem[0]=None
            try: uc.emu_start(pc,0xfffffffc,timeout=3000)
            except UcError: pass
            uc.hook_del(hk); intr.clear(); uc.reg_write(UC_ARM_REG_PC,pc)
            if lastmem[0] is None: err='abort without address at 0x%x'%pc; break
            va,wr=lastmem[0]; cpwr(5,0,0,0,fsr(va,wr)); cpwr(6,0,0,0,va); exc(0x17,16,pc+8)
        else: err='exception %d at 0x%08x lr=0x%08x cpsr=0x%x'%(no,pc,uc.reg_read(UC_ARM_REG_LR),ps_); break
        pc=uc.reg_read(UC_ARM_REG_PC)|(0); continue
    if gpt['en']:
        c_=gptc()
        if idling[0] and c_<gpt['match']:   # stopped early: idle (WFI). Jump to the next timer event
            t_ns[0]+=int((gpt['match']-c_)*1e9/32768)+40000; idle+=1; c_=gptc()
        if c_>=gpt['match']: vic_pend[0]|=1<<7
    def atomic():      # between LDREX and STREX? (an interrupt there breaks the emulator's exclusive monitor)
        if not 0xc0000000<=pc<0xc1000000: return False
        w8=struct.unpack('<10I',uc.mem_read(pc-0xc0000000+0x11200000-32,40))
        return any(x&0x0f900fff==0x01900f9f for x in w8[:8]) and any(x&0x0f900ff0==0x01800f90 for x in w8[7:])
    want=lambda: any(vic_en[i]&vic_pend[i]&~vic_sel[i] for i in(0,1))
    if want():
        for _ in range(400):          # deliver it as soon as the kernel unmasks interrupts, as hardware would
            if (not uc.reg_read(UC_ARM_REG_CPSR)&0x80 and not atomic()) or intr: break
            try: uc.emu_start(pc,0xfffffffc,timeout=40)
            except UcError as e: err='step %s'%e; break
            pc=uc.reg_read(UC_ARM_REG_PC)
        if intr: continue
    if want() and not atomic() and not uc.reg_read(UC_ARM_REG_CPSR)&0x80:
        exc(0x12,0x18,pc+4); pc=VB+0x18; nirq+=1
sig,start,size=struct.unpack('<3I',uc.mem_read(0x7a0000,12)); data=bytes(uc.mem_read(0x7a000c,min(size,131060)))
open(OUT+'.log','wb').write(data[start:]+data[:start] if size>start else data[:start])
print('ended:',stop[0] or err or 'time limit','| emulated %.1f s, real %.0f s, timer interrupts %d, idle %d, pc 0x%08x, exceptions %s'%(t_ns[0]/1e9,time.time()-t0,nirq,idle,pc,dict(excs)))
print('log signature',hex(sig),'bytes',size)
v=[(round(t,2),NAMES.get(c),a,b) for t,c,a,b in pcoms if c in(30,31,44,3)]
print('power commands:',v[:40]); print('modem calls',len(pcoms),'panel commands',len(mddi_writes),mddi_writes[:6]); print('frames',[(round(f[0],2),hex(f[1]) if isinstance(f[1],int) else f[1],hex(f[2]) if isinstance(f[2],int) else f[2]) for f in frames])
if frames and frames[-1][3]:
    from PIL import Image
    f=frames[-1]; px=bytearray()
    for y in range(480):
        for x in range(320):
            p=struct.unpack_from('<H',f[3],y*f[4]+x*2)[0]; px+=bytes(((p>>11)*255//31,(p>>5&63)*255//63,(p&31)*255//31))
    Image.frombytes('RGB',(320,480),bytes(px)).save(OUT+'.png')

if SYM:
    top=PROF.most_common(14)
    a=[hex(x) for k,_ in top for x in k]
    o=subprocess.run(['arm-linux-gnueabi-addr2line','-f','-e',SYM]+a,capture_output=True,text=True).stdout.split('\n')[0::2]
    for i,(k,n) in enumerate(top): print(n,hex(k[0]),o[2*i],'<-',o[2*i+1])

print('i2c',dict(i2clog))
print('writes per block',{hex(k):v for k,v in log.most_common(14)})
