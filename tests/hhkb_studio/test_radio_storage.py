"""Last BLE profile uses an unused settings slot and the existing save owner."""
from pathlib import Path
import subprocess,tempfile,unittest
try:
    from .test_radio_routing import ROOT, function
except ImportError:
    from test_radio_routing import ROOT, function

class RadioStorageTests(unittest.TestCase):
    def test_last_slot_does_not_overwrite_keymap_or_tap_settings(self):
        text=(ROOT/'keyboards/hhkb_studio/platform/studio_vial_storage.c').read_text()
        defines='\n'.join(line for line in text.splitlines() if line.startswith(('#define STUDIO_BT_SLOT_SETTING ', '#define STUDIO_SETTINGS_MAGIC ')))
        code=defines+'\n'+'\n'.join(function(text,sig) for sig in ('uint8_t studio_radio_last_slot(', 'void studio_radio_save_slot(', 'void vial_keyboard_eeprom_task('))
        harness=r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)
static struct {struct {uint32_t settings_magic;uint16_t settings[26];} data;} vial_storage;
static volatile uint8_t pending_bt_slot=0xff;
static unsigned saves;
static uint16_t vial_settings_value(uint8_t id,uint16_t fallback) {
 if(vial_storage.data.settings_magic!=0x51534D31 || !vial_storage.data.settings[id]) return fallback;
 return vial_storage.data.settings[id]-1;
}
static void vial_eeprom_save(void) {++saves;}
'''+code+r'''
int main(void) {
 assert(studio_radio_last_slot()==0);
 studio_radio_save_slot(3);assert(studio_radio_last_slot()==3 && !saves);
 vial_keyboard_eeprom_task();assert(saves==1 && studio_radio_last_slot()==3);
 vial_storage.data.settings[21]=101; // pointer speed
 vial_storage.data.settings[22]=2; // permissive hold
 vial_storage.data.settings[25]=151; // quick tap
 studio_radio_save_slot(1);studio_radio_save_slot(2);vial_keyboard_eeprom_task();
 assert(studio_radio_last_slot()==2 && saves==2);
 assert(vial_storage.data.settings[21]==101 && vial_storage.data.settings[22]==2 && vial_storage.data.settings[25]==151);
 studio_radio_save_slot(2);vial_keyboard_eeprom_task();assert(saves==2);
 studio_radio_save_slot(255);vial_keyboard_eeprom_task();assert(studio_radio_last_slot()==2 && saves==2);
 vial_storage.data.settings[STUDIO_BT_SLOT_SETTING]=99;assert(studio_radio_last_slot()==0);
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as t:
            src=Path(t)/'storage.c';src.write_text(harness);exe=Path(t)/'storage'
            subprocess.run(['clang','-std=c11','-Wall','-Wextra','-Werror',str(src),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
