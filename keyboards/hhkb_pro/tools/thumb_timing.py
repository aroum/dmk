"""Explicit, configurable Cortex-M0+ timing assumptions (integer core cycles).
Base costs: ARM DDI0484C table 3-1. Bus/fetch costs are assumptions, not measurements.
"""
from dataclasses import dataclass
from thumb_core import access, condition

@dataclass(frozen=True)
class Timing:
    apb_read: int = 1
    apb_write: int = 1
    gpio_wait: int = 0
    flash_fetch: int = 1
    flash_data: int = 1
    adc_trigger: int = 9
    adc_result: int = 5
    timer_phase: int = 0
    adc_conversion: int = 28
    def __post_init__(self):
        if any(not isinstance(v,int) or v<0 for v in vars(self).values()):
            raise ValueError('timing must be non-negative integer cycles')
        if self.timer_phase>=8: raise ValueError('timer phase must be 0..7')
    def cost(self, pc,h,h2,size,reg,flags):
        addr=access(h,pc,reg)
        extra=0
        if addr is not None:
            write= (h&0xf000==0x5000 and ((h>>9)&7)<3) or (h&0xf000!=0x5000 and h&0xf800!=0x4800 and not h&0x800)
            if 0x50000000<=addr<0x60000000: base=1;extra=self.gpio_wait
            else:
                base=2
                if 0x40000000<=addr<0x50000000:extra=self.apb_write if write else self.apb_read
                elif 0x08000000<=addr<0x10000000:extra=self.flash_data
            kind='store' if write else 'load'
        elif h&0xfe00 in (0xb400,0xbc00):
            base=1+(h&255).bit_count()+bool(h&256)+2*int(h&0xff00==0xbd00);kind='stack'
        elif h&0xf000==0xc000:
            count=(h&255).bit_count();base=1+count;kind='multiple'
            addr=reg((h>>8)&7)
            if 0x08000000<=addr<0x10000000:extra=count*self.flash_data
            elif 0x40000000<=addr<0x50000000:extra=count*(self.apb_read if h&0x800 else self.apb_write)
        elif h&0xf000==0xd000 and (h>>8)&15<14:
            base=1+condition((h>>8)&15,flags);kind='branch'
        elif h&0xf800==0xe000 or h&0xff00==0x4700 or (size==4 and h&0xf800==0xf000 and h2&0xd000==0xd000):base=2;kind='branch'
        elif h&0xfc00==0x4400 and ((h&7)|((h>>4)&8))==15 and (h>>8)&3 in (0,2):base=2;kind='branch'
        elif size==4:
            # MRS/MSR and barriers: base model, no system-bus contention.
            base=3 if h==0xf3ef or h&0xfff0==0xf380 else 1;kind='system'
        else:base=1;kind='alu'
        fetch=self.flash_fetch*(size//2) if 0x08000000<=pc<0x10000000 else 0
        return base+extra+fetch,kind,extra,fetch
