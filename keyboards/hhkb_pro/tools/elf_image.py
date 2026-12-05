"""Minimal little-endian ELF32 ARM loader for firmware images and symbols."""
import struct
from pathlib import Path

def load_elf(path, bin_path=None):
    b=Path(path).read_bytes()
    if b[:6]!=b'\x7fELF\x01\x01' or struct.unpack_from('<H',b,18)[0]!=40:
        raise ValueError('expected little-endian ARM ELF32')
    _,_,_,_,_,phoff,shoff,_,_,phsize,phnum,shsize,shnum,_=struct.unpack_from('<16sHHIIIIIHHHHHH',b)
    ph=[struct.unpack_from('<8I',b,phoff+i*phsize) for i in range(phnum)]
    raw=Path(bin_path).read_bytes() if bin_path else None
    base=min(p[3] for p in ph if p[0]==1 and p[4])
    segments=[]
    for typ,off,va,pa,fs,ms,flags,align in ph:
        if typ==1 and fs:
            data=b[off:off+fs] if raw is None else raw[pa-base:pa-base+fs]
            if len(data)!=fs:raise ValueError('BIN does not match ELF load layout')
            segments.append((va,data))
    if raw is not None and len(raw)!=max(p[3]-base+p[4] for p in ph if p[0]==1 and p[4]):
        raise ValueError('BIN size does not match ELF load layout')
    sh=[struct.unpack_from('<10I',b,shoff+i*shsize) for i in range(shnum)]
    symbols={}; funcs=[]
    for s in sh:
        if s[1]!=2:continue
        strings=sh[s[6]]; st=b[strings[4]:strings[4]+strings[5]]
        for off in range(s[4],s[4]+s[5],s[9]):
            name,val,size,info,other,idx=struct.unpack_from('<IIIBBH',b,off)
            if not name or not idx:continue
            key=st[name:st.index(b'\0',name)].decode('ascii',errors='replace')
            if key.startswith('$'):continue
            if info&15==2:
                val &=~1
                if size:funcs.append((val,size,key))
            symbols[key]=val
    return segments,symbols,sorted(funcs)
