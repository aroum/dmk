"""Small ARMv6-M interpreter for the scan workload, not a general MCU emulator.
Unknown instructions fail closed. No exceptions/interrupts or cycle timing here.
Registers 0..15, flags NZCV in bits 31..28, PRIMASK separately.
"""
import struct

MASK = 0xffffffff
N,Z,C,V = 1<<31,1<<30,1<<29,1<<28

def sign(x, bits):
    return x - (1 << bits) if x & (1 << (bits-1)) else x

def condition(c, f):
    n,z,cy,v = (bool(f & b) for b in (N,Z,C,V))
    return (z, not z, cy, not cy, n, not n, v, not v, cy and not z,
            not cy or z, n==v, n!=v, not z and n==v, z or n!=v)[c]

def wide(h):
    return h >> 11 in (29,30,31)

def access(h, pc, reg):
    """Single load/store effective address; multi-register handled separately."""
    if h & 0xf800 == 0x4800:
        return ((pc+4)&~3) + 4*(h&255)
    if h & 0xf000 == 0x5000:
        return (reg((h>>3)&7)+reg((h>>6)&7))&MASK
    if h & 0xe000 == 0x6000:
        scale=1 if h&0x1000 else 4
        return (reg((h>>3)&7)+((h>>6)&31)*scale)&MASK
    if h & 0xf000 == 0x8000:
        return (reg((h>>3)&7)+((h>>6)&31)*2)&MASK
    if h & 0xf000 == 0x9000:
        return (reg(13)+4*(h&255))&MASK
    return None

class ThumbCore:
    def __init__(self, code_hook, read_hook, write_hook):
        self.r=[0]*16
        self.flags=0
        self.primask=0
        self.code_hook=code_hook
        self.read_hook=read_hook
        self.write_hook=write_hook
        self.regions=[]
    def map(self,a,n): self.regions.append((a,a+n,bytearray(n)))
    def locate(self,a,n):
        for lo,hi,b in self.regions:
            if lo<=a and a+n<=hi: return b,a-lo
        raise RuntimeError(f'unmapped memory {a:#x} size {n}')
    def mem_read(self,a,n):
        b,o=self.locate(a,n); return bytes(b[o:o+n])
    def mem_write(self,a,data):
        b,o=self.locate(a,len(data)); b[o:o+len(data)]=data
    def load(self,a,n):
        if 0x40000000<=a<0x40100000: return self.read_hook(a,n)
        return int.from_bytes(self.mem_read(a,n),'little')
    def store(self,a,n,v):
        v &= (1<<(8*n))-1
        self.write_hook(a,n,v)
        if 0x40000000<=a<0x40100000: return
        self.mem_write(a,v.to_bytes(n,'little'))
    def nz(self,x):
        x &= MASK; self.flags=(self.flags&~(N|Z)) | (N if x&N else 0) | (Z if not x else 0); return x
    def carry(self,c): self.flags=(self.flags&~C)|(C if c else 0)
    def add(self,a,b,c=0):
        s=a+b+c; x=self.nz(s); self.carry(s>MASK)
        self.flags=(self.flags&~V)|(V if (~(a^b)&(a^x)&N) else 0); return x
    def sub(self,a,b,c=1): return self.add(a,(~b)&MASK,c)
    def shift(self,x,n,op):
        if not n: return self.nz(x)
        if op==0:
            self.carry((x>>(32-n))&1 if n<=32 else 0); x=x<<n if n<32 else 0
        elif op==1:
            self.carry((x>>(n-1))&1 if n<=32 else 0); x=x>>n if n<32 else 0
        elif op==2:
            self.carry((x>>(min(n,32)-1))&1); x=sign(x,32)>>min(n,32)
        else:
            n%=32; x=((x>>n)|(x<<(32-n)))&MASK; self.carry(x&N)
        return self.nz(x)
    def run(self, start, end, limit=50_000_000):
        r=self.r; pc=start&~1
        for _ in range(limit):
            if pc==end: r[15]=pc; return
            h=int.from_bytes(self.mem_read(pc,2),'little'); n=4 if wide(h) else 2
            h2=int.from_bytes(self.mem_read(pc+2,2),'little') if n==4 else 0
            r[15]=pc+4
            self.code_hook(pc,h,h2,n)
            nxt=pc+n; d=h&7; s=(h>>3)&7; m=(h>>6)&7
            if h&0xe000==0 and h&0x1800!=0x1800:
                op=(h>>11)&3; sh=(h>>6)&31; r[d]=self.shift(r[s],sh or (32 if op else 0),op)
            elif h&0xf800==0x1800:
                b=m if h&0x400 else r[m]; r[d]=self.sub(r[s],b) if h&0x200 else self.add(r[s],b)
            elif h&0xe000==0x2000:
                op=(h>>11)&3; d=(h>>8)&7; b=h&255
                if op==0:r[d]=self.nz(b)
                elif op==1:self.sub(r[d],b)
                elif op==2:r[d]=self.add(r[d],b)
                else:r[d]=self.sub(r[d],b)
            elif h&0xfc00==0x4000:
                op=(h>>6)&15; a,b=r[d],r[s]
                if op==0:r[d]=self.nz(a&b)
                elif op==1:r[d]=self.nz(a^b)
                elif op in (2,3,4,7):r[d]=self.shift(a,b&255,{2:0,3:1,4:2,7:3}[op])
                elif op==5:r[d]=self.add(a,b,int(bool(self.flags&C)))
                elif op==6:r[d]=self.sub(a,b,int(bool(self.flags&C)))
                elif op==8:self.nz(a&b)
                elif op==9:r[d]=self.sub(0,b)
                elif op==10:self.sub(a,b)
                elif op==11:self.add(a,b)
                elif op==12:r[d]=self.nz(a|b)
                elif op==13:r[d]=self.nz(a*b)
                elif op==14:r[d]=self.nz(a&~b)
                else:r[d]=self.nz(~b)
            elif h&0xfc00==0x4400:
                op=(h>>8)&3; d=(h&7)|((h>>4)&8); s=(h>>3)&15
                if op==0:r[d]=(r[d]+r[s])&MASK
                elif op==1:self.sub(r[d],r[s])
                elif op==2:r[d]=r[s]
                else:
                    target=r[s]
                    if h&0x80:r[14]=(pc+2)|1
                    nxt=target&~1
                if op in (0,2) and d==15:nxt=r[d]&~1
            elif h&0xf800==0x4800:r[(h>>8)&7]=self.load(access(h,pc,r.__getitem__),4)
            elif h&0xf000==0x5000:
                op=(h>>9)&7; a=access(h,pc,r.__getitem__); size=(4,2,1,1,4,2,1,2)[op]
                if op<3:self.store(a,size,r[d])
                else:
                    x=self.load(a,size); r[d]=(sign(x,size*8) if op in (3,7) else x)&MASK
            elif h&0xe000==0x6000 or h&0xf000 in (0x8000,0x9000):
                a=access(h,pc,r.__getitem__); size=2 if h&0xf000==0x8000 else 1 if h&0xf000==0x7000 else 4
                if h&0xf000==0x9000:d=(h>>8)&7
                if h&0x800:r[d]=self.load(a,size)
                else:self.store(a,size,r[d])
            elif h&0xf000==0xa000:
                r[(h>>8)&7]=((r[13] if h&0x800 else (pc+4)&~3)+4*(h&255))&MASK
            elif h&0xff00==0xb000:r[13]=(r[13]+(-1 if h&128 else 1)*4*(h&127))&MASK
            elif h&0xff00==0xb200:
                op=(h>>6)&3; bits=16 if op%2==0 else 8; x=r[s]&((1<<bits)-1);r[d]=(sign(x,bits) if op<2 else x)&MASK
            elif h&0xfe00 in (0xb400,0xbc00):
                pop=bool(h&0x800); regs=[i for i in range(8) if h&(1<<i)]
                if h&0x100:regs.append(15 if pop else 14)
                if not pop:r[13]-=4*len(regs)
                for i,k in enumerate(regs):
                    a=r[13]+4*i
                    if pop:r[k]=self.load(a,4)
                    else:self.store(a,4,r[k])
                if pop:
                    r[13]+=4*len(regs)
                    if 15 in regs:nxt=r[15]&~1
            elif h in (0xb662,0xb672):self.primask=int(h==0xb672)
            elif h==0xbf00:pass
            elif h&0xf000==0xc000:
                base=(h>>8)&7; a=r[base]; regs=[i for i in range(8) if h&(1<<i)]
                for i,k in enumerate(regs):
                    if h&0x800:r[k]=self.load(a+4*i,4)
                    else:self.store(a+4*i,4,r[k])
                if not(h&0x800 and base in regs):r[base]=a+4*len(regs)
            elif h&0xf000==0xd000 and (h>>8)&15<14:
                if condition((h>>8)&15,self.flags):nxt=pc+4+2*sign(h&255,8)
            elif h&0xf800==0xe000:nxt=pc+4+2*sign(h&2047,11)
            elif h&0xf800==0xf000 and h2&0xd000==0xd000:
                S=(h>>10)&1; j1=(h2>>13)&1; j2=(h2>>11)&1
                imm=(S<<24)|((1^(j1^S))<<23)|((1^(j2^S))<<22)|((h&1023)<<12)|((h2&2047)<<1)
                r[14]=(pc+4)|1;nxt=pc+4+sign(imm,25)
            elif h==0xf3ef and h2&0xf0ff==0x8010:r[(h2>>8)&15]=self.primask
            elif h&0xfff0==0xf380 and h2==0x8810:self.primask=r[h&15]&1
            elif h==0xf3bf and h2 in (0x8f4f,0x8f5f,0x8f6f):pass
            else:raise NotImplementedError(f'instruction {h:04x} {h2:04x} at {pc:08x}')
            pc=nxt&MASK
        raise RuntimeError(f'instruction limit at {pc:#x}')
