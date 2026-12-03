"""Exercise the production 128-byte console and deferred phase output."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from .test_hybrid_button import ROOT, function


class PhaseConsoleTest(unittest.TestCase):
    def test_scan_and_snapshot_survive_queue_drain(self):
        usb = (ROOT / 'dmk_core/drivers/usb_descriptors.c').read_text()
        usb = usb[usb.index('#ifndef CONSOLE_BUF_SIZE'):]
        matrix = (ROOT / 'keyboards/hhkb_pro/modules/ec/matrix.c').read_text()
        harness = r'''
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#define CONSOLE_BUF_SIZE 128
#define DEBUG_CONSOLE_ENABLE 1
#define HHKB_SCAN_PHASE_PROFILE 1
#define HHKB_SCAN_SLOT_PROFILE 2
#define HHKB_SCAN_DIAGNOSTICS 1
#define HHKB_SCAN_TIMER_TICKS_PER_US 32
#define ITF_NUM_CONSOLE 0
#define taskSCHEDULER_NOT_STARTED 0
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)
static char s_console_buf[CONSOLE_BUF_SIZE];
static uint16_t s_console_head, s_console_tail;
static uint32_t s_pending_phase_sample, slot_times, hhkb_slot_times;
static uint16_t slot_pulse, hhkb_slot_pulse;
static uint32_t hhkb_scan_phase_sample;
static uint32_t s_matrix_scan_us, s_matrix_scan_max_us, s_matrix_work_max_us;
static uint32_t s_matrix_scan_deadline_misses, s_matrix_queue_full;
static char received[1024];
static unsigned received_len;
static int xTaskGetSchedulerState(void){return 0;}
static void usb_notify_task(void){}
static bool keyboard_paranoid_mode(void){return false;}
static bool tud_mounted(void){return true;}
static bool tud_suspended(void){return false;}
static bool tud_hid_n_ready(int n){(void)n;return true;}
static void hhkb_cal_log_flush(void){}
static void tud_hid_n_report(int n,int id,const void *data,unsigned size){
 (void)n;(void)id;const char *bytes=data;
 for(unsigned i=0;i<size;++i)if(bytes[i])received[received_len++]=bytes[i];
}
'''
        for signature in ('void debug_console_write(', 'void fmt_emit(', 'void fmt_uint(',
                          'int dmk_vsnprintf(', 'void debug_console_printf('):
            harness += function(usb, signature) + '\n'
        harness += function(matrix, 'void hhkb_scan_phase_log_flush(') + '\n'
        harness += function(matrix, 'void hhkb_slot_log_flush(') + '\n'
        harness += function(matrix, 'void hhkb_get_scan_diagnostics(') + '\n'
        harness += function(usb, 'void debug_console_flush(') + '\n'
        harness += r'''
int main(void){
 const char *scan="[SCAN] actual=927 Hz | raw=952 us (max 979) work_max=989 us | miss=7754 q_full=0 (usb=481)\r\n";
 hhkb_slot_times=(54u<<16)|7u; hhkb_slot_pulse=19;
 hhkb_scan_phase_sample=(80u<<16)|96u;
 hhkb_get_scan_diagnostics(0,0,0,0,0);
 assert(s_console_head==s_console_tail); // getter must not crowd out SCAN
 debug_console_printf("%s",scan);
 hhkb_scan_phase_sample=(999u<<16)|999u; // later scans must not change the snapshot
 for(unsigned i=0;i<10;++i)debug_console_flush();
 assert(strstr(received,scan)==received);
 assert(strstr(received,"[SCAN_PHASE] R2 C0 process_ticks=80 adc_ticks=96 ticks_per_us=32\r\n"));
 assert(!strstr(received,"999"));
 assert(strstr(received,"[SLOT] mode=2 slot=54 gap=7 pulse=19 ticks/us=32\r\n"));
 assert(s_pending_phase_sample==0);
 unsigned old=received_len;
 for(unsigned i=0;i<10;++i)debug_console_flush();
 assert(received_len==old); // no duplicate output without another sample
 puts("SCAN and phase snapshot survived 128-byte queue and HID fragmentation");
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / 'console.c'
            binary = Path(tmp) / 'console'
            source.write_text(harness)
            subprocess.run(['clang', '-std=c11', '-Wall', '-Wextra', '-Werror',
                            str(source), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
