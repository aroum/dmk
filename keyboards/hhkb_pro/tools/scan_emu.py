#!/usr/bin/env python3
"""HHKB scan emulator. Unicorn default; optional limited independent Thumb backend.
Legacy mode preserves the original CPI and peripheral model for A/B.
Timing mode uses integer Cortex-M0+ costs and explicit peripheral assumptions.
Adapted from blandjelly/dmk (MIT), issue #8; see LICENSE.scan_emu.
"""
import argparse,bisect,collections,csv,re,statistics,struct
from pathlib import Path
from elf_image import load_elf
from thumb_core import ThumbCore
from thumb_timing import Timing

RETURN_ADDRESS=0x08000100
CYCLES_PER_TIM2_TICK=8
ADC_CONVERSION_CYCLES=28
TIM2_CNT,RCC_APB1ENR=0x40000024,0x40021038
ADC_ISR,ADC_CR,ADC_DR=0x40012400,0x40012408,0x40012440
GPIOB_BSRR,GPIOB_BRR=0x50000418,0x50000428
GPIOC_BSRR,GPIOC_BRR=0x50000818,0x50000828

# Hybrid Type-S JIS USB 1 kHz idle, RT/SOF off, rate diagnostics on.
# Hardware median from issue #38 comment 7439723564 (19773a9), divided by
# the default timing model median for raw scan plus pending calibration handling.
HYBRID_JIS_USB_IDLE_SCALE = 893.0 / 851.84375

class UnicornCore:
    def __init__(self,code_hook,read_hook,write_hook):
        from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_MODE_MCLASS,UC_HOOK_CODE,UC_HOOK_MEM_WRITE
        from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC,UC_ARM_REG_XPSR
        self.uc=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
        self.ids=[UC_ARM_REG_R0+i for i in range(13)]+[UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_PC]
        self.flagid=UC_ARM_REG_XPSR
        self.uc.mmio_map(0x40000000,0x00100000,lambda uc,o,n,u:read_hook(0x40000000+o,n),None,
                        lambda uc,o,n,v,u:write_hook(0x40000000+o,n,v),None)
        # Normal memory write hook handles GPIO; MMIO handled by its own callback.
        self.uc.hook_add(UC_HOOK_MEM_WRITE,lambda uc,t,a,n,v,u:write_hook(a,n,v) if not 0x40000000<=a<0x40100000 else None)
        def on_code(uc,a,n,u):
            data=uc.mem_read(a,n); h=int.from_bytes(data[:2],'little');h2=int.from_bytes(data[2:],'little')
            code_hook(a,h,h2,n)
        self.uc.hook_add(UC_HOOK_CODE,on_code)
        self.r=self
    def __getitem__(self,k):return self.uc.reg_read(self.ids[k])
    def __setitem__(self,k,v):self.uc.reg_write(self.ids[k],v)
    @property
    def flags(self):return self.uc.reg_read(self.flagid)
    def map(self,a,n):self.uc.mem_map(a,n)
    def mem_read(self,a,n):return self.uc.mem_read(a,n)
    def mem_write(self,a,b):self.uc.mem_write(a,bytes(b))
    def run(self,start,end,limit=50_000_000):
        self.uc.emu_start(start|1,end,count=limit)
        if self[15]!=end:raise RuntimeError('execution stopped before return')

class ScanEmulator:
    def __init__(self,elf_path,cpi_ram=1.3,cpi_flash=2.0,periph_extra=2,*,
                 timing=None,backend='unicorn',bin_path=None,eeprom=None,adc_samples=None):
        self.cycles=0.0 if timing is None else 0
        self.timing=timing;self.backend=backend
        self.cpi_ram=cpi_ram;self.cpi_flash=cpi_flash;self.periph_extra=periph_extra
        self.reading=0;self.adc_start=-1e9;self.adc_ready=None;self.adc_eoc=False
        self.registers={0x40000000:1,ADC_CR:1}
        self.events=[];self.record_events=False;self.counting=None
        self.costs=collections.Counter();self.accesses=collections.Counter();self.adc_count=0
        self.adc_samples=adc_samples;self.sample_index=0
        if adc_samples is not None and (not adc_samples or any(not 0<=v<=4095 for v in adc_samples)):
            raise ValueError('invalid ADC sample values')
        segments,self.symbols,self.functions=load_elf(elf_path,bin_path)
        # GCC can rename private data when splitting a Hybrid LTO link.
        for name in ('s_rt_cfg', 's_actuation_offset_pct', 's_debug_flags'):
            if name not in self.symbols:
                matches = [address for symbol, address in self.symbols.items()
                           if re.fullmatch(rf'{name}\.lto_priv\.\d+', symbol)]
                if len(matches) == 1:
                    self.symbols[name] = matches[0]
        self.function_starts=[f[0] for f in self.functions]
        core_cls=UnicornCore if backend=='unicorn' else ThumbCore
        self.core=core_cls(self._code,self._read,self._write)
        self.uc=self.core.uc if backend=='unicorn' else self.core
        self.core.map(0x08000000,0x00100000)
        self.core.map(0x20000000,0x00010000 if timing is None else 0x5000)
        self.core.map(0x50000000,0x00002000);self.core.map(0xe0000000,0x00100000)
        self.core.mem_write(0x08080000,b'\xff'*0x2000)
        for a,data in segments:self.core.mem_write(a,data)
        if eeprom is not None:
            data=Path(eeprom).read_bytes()
            if len(data)>0x2000:raise ValueError('EEPROM image too large')
            self.core.mem_write(0x08080000,data)
        self.stack_top=0x2000f000 if timing is None else self.symbols.get('_estack',0x20005000)-0x40
        self.matrix=0x2000e000 if timing is None else self.symbols['s_matrix_state']
    def function_name(self,address):
        i=bisect.bisect_right(self.function_starts,address)-1
        if i>=0 and address<self.functions[i][0]+self.functions[i][1]:return self.functions[i][2]
        return '?'
    def _code(self,pc,h,h2,n):
        if self.timing is None:
            cost=self.cpi_ram if pc>=0x20000000 else self.cpi_flash;kind='legacy';bus=fetch=0
        else:
            cost,kind,bus,fetch=self.timing.cost(pc,h,h2,n,self.core.r.__getitem__,self.core.flags)
        self.cycles+=cost
        self.costs['instructions']+=1;self.costs[kind]+=cost-bus-fetch
        self.costs['bus/data wait']+=bus;self.costs['flash fetch wait']+=fetch
        if self.counting is not None:self.counting[self.function_name(pc)]+=1
    def event(self,name):
        if self.record_events:self.events.append((name,self.cycles))
    def _advance_adc(self):
        if self.adc_ready is not None and self.cycles>=self.adc_ready:
            self.adc_ready=None;self.adc_eoc=True;self.registers[ADC_CR]&=~4
    def _read(self,a,n):
        self.accesses[('read',a)]+=1
        if a==TIM2_CNT:return int((self.cycles+(self.timing.timer_phase if self.timing else 0))/8)&0xffff
        if a==RCC_APB1ENR:return self.registers.get(a,0)|1
        if self.timing is None:
            if a==ADC_ISR:return 1|(4 if self.cycles-self.adc_start>=28 else 0)
            if a==ADC_CR:return 1
            if a==ADC_DR:self.event('adc_read');return self.reading if self.adc_samples is None or not self.sample_index else self.adc_samples[self.sample_index-1]
        else:
            self._advance_adc()
            if a==ADC_ISR:return (self.registers[ADC_CR]&1)|(4 if self.adc_eoc else 0)
            if a==ADC_DR:
                self.adc_eoc=False;self.event('adc_read')
                return self.reading if self.adc_samples is None or not self.sample_index else self.adc_samples[self.sample_index-1]
        return self.registers.get(a,0)
    def _write(self,a,n,v):
        if 0x40000000<=a<0x60000000:
            self.accesses[('write',a)]+=1
            if self.timing is None:self.cycles+=self.periph_extra;self.costs['legacy write extra']+=self.periph_extra
        if 0x40000000<=a<0x40100000:
            if self.timing is not None:self._advance_adc()
            if a==ADC_ISR and self.timing is not None:
                if v&4:self.adc_eoc=False
                return
            if self.timing is not None and a==0x4001240c and v&(1<<15):
                raise NotImplementedError('ADC AUTOFF is outside the USB timing model')
            if self.timing is not None and a==0x40012410 and v&1:
                raise NotImplementedError('ADC oversampling is outside the timing model')
            self.registers[a]=v
            if a==ADC_CR and v&4:
                self.adc_start=self.cycles;self.adc_count+=1;self.sample_index+=1;self.event('adc_start')
                if self.timing is not None:
                    t=self.timing;self.adc_ready=self.cycles+t.adc_trigger+t.adc_conversion+t.adc_result
                    self.adc_eoc=False
        if a==GPIOB_BRR and v&0x0c07:self.event('strobe')
        elif a==GPIOB_BSRR and v&0x0c07 and v!=0x0c07 and not v>>16:self.event('release')
        elif a==GPIOC_BSRR and v&(1<<8):self.event('discharge')
        elif a==GPIOC_BRR and v&(1<<8):self.event('discharge_end')
    def call(self,name,*args):
        self.core.r[13]=self.stack_top;self.core.r[14]=RETURN_ADDRESS|1
        for i,v in enumerate(args):self.core.r[i]=v
        self.core.run(self.symbols[name],RETURN_ADDRESS)
    def read(self,name,fmt,offset=0):return struct.unpack(fmt,bytes(self.core.mem_read(self.symbols[name]+offset,struct.calcsize(fmt))))
    def setup(self,rt_on,offset,rate=False,actuation=None):
        self.call('hhkb_calibration_load')
        self.core.mem_write(self.symbols['s_rt_cfg'],bytes([int(rt_on)]))
        if actuation is not None:
            if not 1<=actuation<=1000:raise ValueError('actuation permille must be 1..1000')
            self.core.mem_write(self.symbols['s_rt_cfg']+2,struct.pack('<H',actuation))
            if 's_actuation_offset_pct' in self.symbols:
                self.core.mem_write(self.symbols['s_actuation_offset_pct'],bytes([actuation//10]))
        if rate:self.core.mem_write(self.symbols['s_debug_flags'],b'\x04')
        self.reading=max(0,min(4095,self.read('s_rt_keys','<H')[0]+offset))
        self.core.mem_write(self.matrix,b'\0'*(32 if self.timing is None else 10))
    def scan(self,include_pending=False):
        self.sample_index=0
        start=self.cycles
        if include_pending:self.call('hhkb_calibration_apply_pending')
        self.call('hhkb_matrix_scan_raw',self.matrix,0)
        if self.adc_samples is not None and self.sample_index!=len(self.adc_samples):
            raise RuntimeError(f'ADC sample count mismatch: {self.sample_index} != {len(self.adc_samples)}')
        return (self.cycles-start)/32

def intervals(events,first,second):
    out=[];last=None
    for name,cycles in events:
        if name==first:last=cycles
        elif name==second and last is not None:out.append((cycles-last)/32);last=None
    return out

def replay_wake(lines, modeled_raw_us):
    """Replay logged USB 1 kHz start offsets against the modeled raw duration."""
    pattern = re.compile(r"\[WAKE\].*?notifications=(\d+) prev=(\d+)/(\d+) current=(\d+)/(\d+)")
    pairs = []
    for line in lines:
        match = pattern.search(line)
        if match and int(match[1]) > 1:
            pairs.append(tuple(int(value) / 4 for value in match.groups()[1:]))
    if not pairs:
        raise ValueError('no [WAKE] samples with multiple notifications')
    print(f'WAKE replay: {len(pairs)} logged pairs, nominal deadline 1000 us')
    for label, offset in (('previous', 0), ('current', 2)):
        starts = [pair[offset] for pair in pairs]
        ends = [pair[offset + 1] for pair in pairs]
        predicted = [start + modeled_raw_us for start in starts]
        over = sum(end >= 1000 for end in predicted)
        measured_over = sum(end >= 1000 for end in ends)
        print(f'{label}: median start={statistics.median(starts):.2f} us, '
              f'modeled raw end={statistics.median(predicted):.2f} us, '
              f'measured work end={statistics.median(ends):.2f} us, '
              f'at or past deadline={over}/{len(pairs)} modeled, {measured_over}/{len(pairs)} measured')


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('command',choices=['time','gaps','profile','cal']);p.add_argument('elf')
    p.add_argument('--backend',choices=['unicorn','thumb'],default='unicorn')
    p.add_argument('--model',choices=['legacy','timing'],default='timing');p.add_argument('--bin')
    p.add_argument('--rt',choices=['on','off'],default='on');p.add_argument('--offset',type=int,default=3)
    p.add_argument('--rate',action='store_true');p.add_argument('--include-pending',action='store_true')
    p.add_argument('--warmup', type=int, default=60,
                   help='scans before measurement to let the threshold cache fill (default: 60)')
    p.add_argument('--scans',type=int,default=9)
    p.add_argument('--actuation',type=int,help='permille, e.g. 750 = 30 VIA units')
    p.add_argument('--eeprom');p.add_argument('--adc-samples',help='CSV: one ADC value per slot, in scan order')
    p.add_argument('--raw-profile', choices=['hybrid-jis-usb-idle'],
                   help='estimate hardware raw time for packed Hybrid JIS at USB 1 kHz, '
                        'RT/SOF off and rate diagnostics on (calibrated in issue #38)')
    p.add_argument('--wake-log', type=Path,
                   help='replay start offsets from a USB 1 kHz [WAKE] log')
    p.add_argument('--trace');p.add_argument('--cpi-ram',type=float,default=1.3);p.add_argument('--cpi-flash',type=float,default=2.)
    for k,v in vars(Timing()).items():p.add_argument('--'+k.replace('_','-'),type=int,default=v)
    a=p.parse_args();timing=Timing(**{k:getattr(a,k) for k in vars(Timing())}) if a.model=='timing' else None
    if a.wake_log and a.command == 'cal':
        p.error('--wake-log requires a timing command')
    if a.raw_profile and (a.command == 'cal' or a.model != 'timing' or a.rt != 'off' or not a.rate):
        p.error('--raw-profile requires a timing command, --model timing, --rt off and --rate')
    if a.raw_profile:
        a.include_pending = True
    samples=None
    if a.adc_samples:
        samples=[int(row[0]) for row in csv.reader(open(a.adc_samples)) if row]
        if not samples or any(not 0<=v<=4095 for v in samples):p.error('invalid ADC samples')
    e=ScanEmulator(a.elf,a.cpi_ram,a.cpi_flash,timing=timing,backend=a.backend,bin_path=a.bin,eeprom=a.eeprom,adc_samples=samples)
    e.setup(a.rt=='on',a.offset,a.rate,a.actuation)
    if a.command=='cal':
        e.call('hhkb_calibration_start')
        for _ in range(18):e.scan()
        def count(name):return sum(b.bit_count() for b in e.core.mem_read(e.symbols[name],8))
        print('after baseline capture: calibrated keys',count('s_calibrated_mask'))
        resting=e.reading;e.reading=min(4095,resting+2000);e.scan();e.scan()
        print('after pressing every key: calibrated keys',count('s_calibrated_mask'))
        e.reading=resting;e.scan();e.scan();print('after release: keys still down',count('s_cal_down_mask'));return
    for _ in range(a.warmup):e.scan(a.include_pending)
    times=[e.scan(a.include_pending) for _ in range(a.scans)]
    print(f'{a.model}/{a.backend}: median={statistics.median(times):.6f} us min={min(times):.6f} max={max(times):.6f}')
    predicted_raw_us = statistics.median(times)
    if a.raw_profile:
        predicted_raw_us *= HYBRID_JIS_USB_IDLE_SCALE
        print(f'hardware raw estimate ({a.raw_profile}): {predicted_raw_us:.2f} us')
    if a.wake_log:
        try:
            with a.wake_log.open(encoding='utf-8', errors='replace') as lines:
                replay_wake(lines, predicted_raw_us)
        except (OSError, ValueError) as exc:
            p.error(str(exc))
    e.costs.clear();e.accesses.clear();e.adc_count=0;e.events.clear();e.record_events=True
    if a.command=='profile':e.counting=collections.Counter()
    t=e.cycles;e.scan(a.include_pending)
    print('ADC conversions:',e.adc_count,'cycles:',round(e.cycles-t,3),'costs:',dict(e.costs))
    if a.command=='gaps' or a.trace:
        for x,y in [('release','strobe'),('discharge','strobe'),('discharge','discharge_end'),('strobe','adc_start'),('adc_start','adc_read'),('adc_read','release')]:
            v=intervals(e.events,x,y)
            if v:print(f'{x}->{y}: n={len(v)} min={min(v):.3f} median={statistics.median(v):.3f} max={max(v):.3f} us')
    if a.trace:
        with open(a.trace,'w',newline='') as f:
            w=csv.writer(f);w.writerow(['event','cycle','us']);w.writerows((name,c-t,(c-t)/32) for name,c in e.events)
    if e.counting is not None:print(e.counting.most_common(20))
    if a.command=='profile':print('peripheral accesses:',dict(e.accesses))

if __name__=='__main__':main()
