"""Run the production scanner against a sequenced ADC and GPIO model."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from .test_hybrid_button import ROOT, function


class ScanPipelineTest(unittest.TestCase):
    def test_ansi_jis_rt_debug_calibration_and_timeout(self):
        source = (ROOT/'keyboards/hhkb_pro/modules/ec/classic_matrix.c').read_text()
        pending_type = source[source.index('typedef struct {'):source.index('// Normalize once')]
        processing = function(source, 'void scan_prepare_pending(') + '\n' + function(source, 'bool scan_process_pending(')
        reporting = function(source, 'void scan_report_pending(')
        scanner = '\n'.join((
            function(source, 'void publish_scan_snapshot('),
            '#if HHKB_SCAN_MODE_SPLIT\nstatic ' + function(source, 'bool scan_finish_pending(') + '\n#endif',
            'static inline ' + function(source, 'bool scan_acquire_matrix('),
            function(source, 'bool hhkb_matrix_scan_raw('),
        )).replace(' __attribute__((section(".RamFunc.scan_tables")))', '')
        repeat_header = (ROOT/'keyboards/hhkb_pro/modules/ec/deep_repeat.h').read_text()
        repeat_constants = '\n'.join(line for line in repeat_header.splitlines() if line.startswith('#define HHKB_REPEAT_'))
        harness = repeat_constants + r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "rapid_trigger.h"
#include "analog_snapshot.h"
#define MATRIX_COLS 15
#define HHKB_SCAN_OPT_LEVEL "O2"
#ifdef HHKB_JIS
#define MATRIX_ROWS 5
#define HHKB_ROW_BITS {1,2,4,1024,2048}
#define HHKB_ROW_MASK 0xc07
#define KEYS 69
#else
#define MATRIX_ROWS 4
#define HHKB_ROW_BITS {1,2,4,1024}
#define HHKB_ROW_MASK 0x407
#define KEYS 60
#endif
#include "scan_cache.h"
#define ADC_CFGR1_AUTOFF 1
#define DEBUG_FLAG_TOPRE 1
#define __builtin_expect(x,y) (x)
volatile uint8_t analog_snapshot_state;
uint8_t analog_snapshot_data[MATRIX_ROWS * MATRIX_COLS];
typedef uint16_t matrix_row_t;
static struct {uint32_t BSRR,BRR;} b,c,d;
#define GPIOB (&b)
#define GPIOC (&c)
#define GPIOD (&d)
#define ADC_CR_ADSTART 1u
#define ADC_ISR_EOC 1u
static struct {uint32_t CFGR1, CR, ISR;} adc;
#define ADC1 (&adc)
static struct {uint32_t APB1ENR;} rcc={1};
#define RCC (&rcc)
#define RCC_APB1ENR_TIM2EN 1
#define TIM_CR1_CEN 1
#define configASSERT(x) assert(x)
static struct {uint16_t CNT;uint32_t CR1;} timer={.CR1=1};
#define TIM2 (&timer)
volatile uint32_t hhkb_scan_phase_sample, hhkb_slot_times;
volatile uint16_t hhkb_slot_pulse;
static rt_key_t s_rt_keys[MATRIX_COLS][MATRIX_ROWS];
static rt_key_t reference[MATRIX_COLS][MATRIX_ROWS];
static hhkb_scan_cache_t s_scan_cache;
static uint16_t repeat_press, repeat_release;
static bool repeat_at_bottom;
static uint16_t s_cal_peak[MATRIX_COLS][MATRIX_ROWS];
static volatile uint16_t hhkb_repeat_config;
static volatile uint8_t hhkb_repeat_depth[MATRIX_ROWS][MATRIX_COLS];
static uint16_t s_cal_samples[MATRIX_COLS][MATRIX_ROWS];
static uint16_t raw[KEYS];
static uint8_t columns[KEYS],rows[KEYS];
static unsigned primask,starts,finishes,reports,captures,peaks,restarts,decrements;
static unsigned next_index,reported_index,debug_index,fault=1000;
static bool converting,debug,calibrating,capture;
static rt_cfg_t cfg;
typedef unsigned TickType_t;
static unsigned mock_tick;
#define pdMS_TO_TICKS(ms) (ms)
static unsigned xTaskGetTickCount(void){return mock_tick;}
const uint16_t *ec_curve_lut;
uint32_t ec_curve_revision;
static int keyboard_get_flat_key_index(unsigned row,unsigned col){
#ifdef HHKB_JIS
 static const unsigned populated[15]={29,27,29,31,29,29,31,29,31,31,31,31,31,31,31};
 if(!(populated[col]&(1u<<row)))return -1;
#endif
 return col*MATRIX_ROWS+row;
}
static bool hhkb_hybrid_on_battery(void){return false;}
static void scan_adc_prepare(bool adc_autoff){assert(adc_autoff == !!(adc.CFGR1 & ADC_CFGR1_AUTOFF));}
static void scan_adc_idle(void){assert(!primask && !converting);}
static void hhkb_record_matrix_scan(void){}
static bool hhkb_cal_is_capturing_baseline(void){return capture;}
static bool hhkb_is_calibrating(void){return calibrating;}
static rt_cfg_t hhkb_get_scan_cfg(void){return cfg;}
static rt_key_t *hhkb_get_rt_key(unsigned col,unsigned row){return &s_rt_keys[col][row];}
#define DEBUG_FLAG_RATE (1U << 2)
static bool hhkb_get_debug_flag(unsigned f){assert(f==1 || f==DEBUG_FLAG_RATE);return f==DEBUG_FLAG_RATE || debug;}
static unsigned __get_PRIMASK(void){return primask;}
static void __disable_irq(void){primask=1;}
static void __set_PRIMASK(unsigned p){primask=p;}
static void scan_wait_since(unsigned start,unsigned us){
 (void)start;
 if(primask) {
   assert(us==((adc.CFGR1 & ADC_CFGR1_AUTOFF) ? 25 : 2));
   assert(!converting && !(adc.CR & ADC_CR_ADSTART));
 } else {
   assert(us==((adc.CFGR1 & ADC_CFGR1_AUTOFF) ? 4 : 2) && !converting);
   assert(GPIOC->BSRR==(1u<<8));
 }
 ++timer.CNT;
}
static __attribute__((unused)) void scan_delay_us(unsigned us){assert(primask && (us==2 || us==3 || us==25));++timer.CNT;}
static bool adc_prepare_sample(void){
 assert(primask && !converting);assert(starts<KEYS);
 static const unsigned bits[MATRIX_ROWS]=HHKB_ROW_BITS;
 assert(GPIOB->BRR==bits[rows[starts]]);
 next_index=starts++;
 return next_index!=fault;
}
static uint16_t adc_finish_sample(void){
 assert(adc.CR & ADC_CR_ADSTART);assert(adc.ISR==ADC_ISR_EOC);assert(primask==!(adc.CFGR1 & ADC_CFGR1_AUTOFF));
 if(next_index){unsigned col=columns[next_index-1],row=rows[next_index-1];assert(s_rt_keys[col][row].down==reference[col][row].down);}
 adc.CR &= ~ADC_CR_ADSTART;++finishes;timer.CNT+=3;return raw[next_index];
}
static void hhkb_cal_accumulate_baseline(unsigned col,unsigned row,unsigned val){
 assert(!primask && !converting && GPIOC->BRR==(1u<<7));assert(finishes==KEYS-(fault<KEYS));while(reported_index==fault)++reported_index;assert(col==columns[reported_index] && row==rows[reported_index]);
 assert(val==raw[reported_index]);++captures;++reported_index;
}
static void hhkb_cal_record_peak(unsigned col,unsigned row,unsigned val){
 assert(!primask && !converting && GPIOC->BRR==(1u<<7));assert(finishes==KEYS-(fault<KEYS));while(reported_index==fault)++reported_index;assert(col==columns[reported_index] && row==rows[reported_index]);
 assert(val==raw[reported_index]);++peaks;++reported_index;
}
static void hhkb_debug_feed_sample(unsigned col,unsigned row,unsigned val,unsigned travel,bool down){
 assert(!primask && !converting);
 while(debug_index==fault)++debug_index;
 assert(col==columns[debug_index] && row==rows[debug_index]);
 assert(val==raw[debug_index]);
 assert(travel==rt_normalize_curve(&reference[col][row],val,ec_curve_lut));
 assert(down==reference[col][row].down);++debug_index;++reports;
}
static void hhkb_calibration_start(void){assert(!primask && !converting);++restarts;}
static void hhkb_cal_decrement_samples(void){assert(!primask && !converting);++decrements;}
'''
        harness += pending_type + processing + '\n' + reporting + '\n' + scanner
        harness += r'''
int main(void){
 (void)hhkb_hybrid_on_battery;(void)d;
 unsigned n=0;
 for(unsigned col=0;col<MATRIX_COLS;++col)for(unsigned row=0;row<MATRIX_ROWS;++row){
#ifdef HHKB_JIS
  static const unsigned populated[15]={29,27,29,31,29,29,31,29,31,31,31,31,31,31,31};
  if(!(populated[col]&(1u<<row)))continue;
#endif
  columns[n]=col;rows[n++]=row;
 }
 assert(n==KEYS);
 matrix_row_t matrix[MATRIX_ROWS]={0},expected[MATRIX_ROWS]={0};
 uint16_t lut[126];for(unsigned i=0;i<126;++i)lut[i]=i*8;
 for(unsigned pass=0;pass<36;++pass){
  mock_tick += 20;
  cfg=(rt_cfg_t){.rt_enabled=(pass/3)%2,.act_pm=750,.release_pm=100,.reset_pm=50,.press_pm=25};
  if(pass%9==0){
   for(unsigned col=0;col<MATRIX_COLS;++col)for(unsigned row=0;row<MATRIX_ROWS;++row){
    s_cal_peak[col][row]=2300;
    rt_key_set_range(&s_rt_keys[col][row],300,2300);rt_key_reset(&s_rt_keys[col][row]);
    rt_key_set_range(&reference[col][row],300,2300);rt_key_reset(&reference[col][row]);
   }
  }
  if(pass%12==0){ec_curve_lut=ec_curve_lut?NULL:lut;++ec_curve_revision;
   for(unsigned col=0;col<MATRIX_COLS;++col)for(unsigned row=0;row<MATRIX_ROWS;++row){rt_key_reset(&s_rt_keys[col][row]);rt_key_reset(&reference[col][row]);}}
  adc.CFGR1=(pass%2)?ADC_CFGR1_AUTOFF:0;
  debug=pass%4!=0;capture=pass%6==0;calibrating=capture || pass%6==1;
  unsigned repeat_percent = pass%2 ? 85 : 100;
  hhkb_repeat_config=((repeat_percent-HHKB_REPEAT_MIN_DEPTH)<<HHKB_REPEAT_DEPTH_SHIFT) |
                     ((pass%3) ? HHKB_REPEAT_ENABLED : 0);
  fault=pass%12==0?(pass?0:KEYS-1):(pass%7==0?pass*17%KEYS:1000);
  bool changed=false;
  for(unsigned i=0;i<KEYS;++i){
   unsigned col=columns[i],row=rows[i];
   raw[i]=(repeat_percent==100 && i<2) ? 2300-i : (i*83+pass*307)%4096;
   bool down=i==fault?reference[col][row].down:rt_update_curve(&reference[col][row],&cfg,raw[i],ec_curve_lut);
   matrix_row_t previous=expected[row];
   if(down)expected[row]|=1u<<col;else expected[row]&=~(1u<<col);
   changed|=previous!=expected[row];
  }
  starts=finishes=reports=captures=peaks=0;reported_index=debug_index=0;
  unsigned before_restart=restarts,before_decrement=decrements;
  assert(hhkb_matrix_scan_raw(matrix, pass % 2)==changed);
#if defined(HHKB_SCAN_PHASE_PROFILE) && HHKB_SCAN_PHASE_PROFILE
  if(pass==0)assert(hhkb_scan_phase_sample==3); // Populated probe slot on both layouts.
#endif
  assert(starts==KEYS && finishes==KEYS-(fault<KEYS));
  assert(reports==(debug?KEYS-(fault<KEYS):0));
  assert(captures==(capture?KEYS-(fault<KEYS):0));assert(peaks==(calibrating && !capture?KEYS-(fault<KEYS):0));
  assert(restarts-before_restart==(capture && fault<KEYS));
  assert(decrements-before_decrement==(capture && fault>=KEYS));
  assert(!memcmp(matrix,expected,sizeof(matrix)));
  assert(!primask && !converting);
  // A second full acquisition at the same tick keeps key processing live
  // while the 20-ms telemetry gate suppresses all per-key debug callbacks.
  starts=finishes=reports=captures=peaks=0;reported_index=debug_index=0;
  analog_snapshot_state = ANALOG_SNAPSHOT_REQUESTED;
  assert(!hhkb_matrix_scan_raw(matrix, pass % 2));
  assert(starts==KEYS && reports==0);
  assert(analog_snapshot_state == ANALOG_SNAPSHOT_READY);
  for(unsigned i=0;i<KEYS;++i){
   unsigned col=columns[i],row=rows[i];
   uint8_t value=analog_snapshot_data[row*MATRIX_COLS+col];
   assert(((value & 0x80)!=0) == ((matrix[row] & (1u<<col))!=0));
   assert((value & 0x7f)<=100);
   rt_scan_cfg_t scan;
   rt_prepare_scan(&scan,&cfg,ec_curve_lut);
   uint16_t depth = rt_scan_normalize(&reference[col][row],raw[i],&scan);
   uint8_t expected_depth = 0;
   if ((hhkb_repeat_config & HHKB_REPEAT_ENABLED) && !calibrating && i!=fault && (matrix[row] & (1u<<col)))
    expected_depth = (repeat_percent==100 ? raw[i]>=2300 : depth>=850) ? 2 : depth>=(repeat_percent-3)*10;
   assert(hhkb_repeat_depth[row][col]==expected_depth);
  }
  assert(!analog_snapshot_begin()); // A read-only snapshot never schedules another scan.
 }
 printf("%u-key pipeline passed order, same-frame flush, RT, calibration, debug and timeout checks\n",KEYS);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src=Path(tmp)/'pipeline.c';src.write_text(harness)
            for jis, profile, slot, split, packed in (
                (False, False, 0, False, False), (True, False, 0, False, False),
                (False, True, 0, False, False), (True, True, 0, False, False),
                (False, False, 1, False, False), (True, False, 2, False, False),
                (False, False, 0, True, False), (True, False, 0, True, False),
                (True, True, 2, True, False), (True, True, 2, True, True),
                (True, False, 0, False, True), (False, False, 0, False, True),
            ):
                out=Path(tmp)/('jis' if jis else 'ansi')
                args=['clang','-std=c11','-Wall','-Wextra','-Werror','-O2']
                if slot:
                    args += ['-DHHKB_SCAN_EARLY_DISCHARGE=1', '-DHHKB_SCAN_USB_FAST=1',
                             '-DHHKB_SCAN_ROW_ORDER=1', f'-DHHKB_SCAN_SLOT_PROFILE={slot}']
                if split:args+=['-DHHKB_SCAN_MODE_SPLIT=1']
                if packed:args+=['-DHHKB_SCAN_JIS_PACKED=1']
                if jis:args+=['-DHHKB_JIS']
                if profile:args+=['-DHHKB_SCAN_PHASE_PROFILE=1']
                args+=['-I',str(ROOT/'modules/analog/rapid_trigger'),'-I',str(ROOT/'keyboards/hhkb_pro/modules/ec'),'-I',str(ROOT/'dmk_core/include'),
                       str(ROOT/'modules/analog/rapid_trigger/rapid_trigger.c'),str(src),'-o',str(out)]
                subprocess.run(args,check=True)
                subprocess.run([str(out)],check=True)
