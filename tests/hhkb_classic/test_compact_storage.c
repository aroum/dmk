#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "config.h"
#include "../../dmk_core/include/keys.h"
#include "vial.h"
#include "ec_settings.h"
#include "stm32l0xx.h"
flash_t flash;
flash_t *FLASH=&flash;
const uint8_t keyboard_layout[][2]=LAYOUT;
uint32_t dynamic_keymap[4][NUM_KEYS];
vial_storage_t vial_storage;
static uint32_t memory[1536];
static int budget=-1;
static unsigned writes;
static bool inject_write(volatile uint32_t *p,uint32_t v) {
    assert(p>=memory && p<memory+1536);
    if(budget==0) return false;
    if(budget>0) --budget;
    *p=v; ++writes; return true;
}
#define HHKB_STORAGE_LOCK() ((void)0)
#define HHKB_STORAGE_UNLOCK() ((void)0)
#define HHKB_EEPROM_WRITE inject_write
#define HHKB_EEPROM_BASE ((uintptr_t)memory)
#define SLOT_ADDRESS ((uintptr_t)&memory[0x600/4])
#include "../../keyboards/hhkb_pro/modules/via_settings/hhkb_keymap_storage.c"
#ifdef HHKB_KEY_OVERRIDE_COUNT
hhkb_key_override_t hhkb_key_overrides[HHKB_KEY_OVERRIDE_COUNT];
static const hhkb_key_override_t rules[] = {
    {1, 0, K_B, K_LEFT}, {1, 0, K_F, K_RIGHT}, {1, 0, K_P, K_UP},
    {1, 0, K_N, K_DOWN}, {1, 0, K_H, K_BSPC},
    {2, 1, K_A, K_B}, {2, 1, K_B, K_C}, {2, 1, K_C, K_D},
    {4, 2, K_D, K_E}, {4, 2, K_E, K_F}, {4, 2, K_F, K_G},
    {8, 3, K_G, K_H}, {8, 3, K_H, K_I}, {8, 3, K_I, K_J},
    {3, 0, K_J, K_K}, {3, 0, K_K, K_L},
};
#endif
static hhkb_eeprom_cal_t cal;
static unsigned reader_calls;
static uint8_t counted_read(size_t i,void *ctx) { ++reader_calls; return ((uint8_t *)ctx)[i]; }
static void defaults(void) {
#ifdef HHKB_KEY_OVERRIDE_COUNT
    memset(hhkb_key_overrides, 0, sizeof(hhkb_key_overrides));
#endif
    memset(dynamic_keymap,0,sizeof(dynamic_keymap));
    memset(&vial_storage,0,sizeof(vial_storage));
    memset(&cal,0,sizeof(cal)); cal.magic=USER_EEPROM_MAGIC; cal.version=USER_EEPROM_VERSION;
    for(unsigned i=0;i<NUM_KEYS;++i) {
        unsigned r=c_positions[i][0],c=c_positions[i][1];
        cal.baseline[c][r]=300+i; cal.peak[c][r]=2800+i;
        dynamic_keymap[0][i]=4+i;
        dynamic_keymap[1][i]=0x10000000+(i%10);
    }
    cal.rt.act_pm=750; cal.led_mode[0]=0xa1;cal.led_mode[1]=0xf4;cal.reserved[1]=0xf3;
    cal.crc16=hhkb_storage_crc16((uint8_t *)&cal.baseline,sizeof(cal)-8);
}
static void reboot(void) {
    c_initialized=c_keymap_ready=c_cal_ready=c_pending=c_blocked=c_packing=false;
    c_active=c_target=-1; c_stage=0;
    c_generation=0; c_status="Not saved";
    active_slot=target_slot=-1; generation=stage=0; pending=false;
    defaults();
    hhkb_compact_load_cal(&cal);
    vial_keyboard_keymap_load(); hhkb_compact_save_cal(&cal);
}
static void poll(void) { for(unsigned i=0;i<2500;++i) vial_keyboard_keymap_poll(); }
static void fresh(void) { memset(memory,0,sizeof(memory));budget=-1;reboot(); }
static void legacy(unsigned n,unsigned gen,unsigned key) {
    uint32_t *p=(void *)slot(n);p[0]=SLOT_MAGIC;p[1]=gen;p[3]=SLOT_COMMIT;
    memcpy(p+4,dynamic_keymap,sizeof(dynamic_keymap));p[4]=key;
    memcpy(p+4+KEYMAP_WORDS,vial_storage.data.combos,sizeof(vial_storage.data.combos));
    memcpy(p+4+KEYMAP_WORDS+COMBO_WORDS,vial_storage.data.macro_buffer,sizeof(vial_storage.data.macro_buffer));
    p[2]=slot_hash(p);
}
#ifdef HHKB_KEY_OVERRIDE_COUNT
static void test_override_capacity(void) {
    // Deterministic keymap prefixes produce an exact fit, one byte short and a full slot.
    const unsigned sizes[] = {C_CAPACITY - sizeof(hhkb_key_overrides), C_CAPACITY - sizeof(hhkb_key_overrides) + 1, C_CAPACITY};
#ifdef HHKB_JIS
    const unsigned prefixes[] = {531, 532, 605};
#else
    const unsigned prefixes[] = {568, 570, 634};
#endif
    for (unsigned n = 0; n < 3; ++n) {
        fresh();
        hhkb_key_overrides[15] = rules[15];
        poll();
        reboot();
        assert(hhkb_key_overrides[15].modifiers == rules[15].modifiers);
        uint32_t rng = 8;
        for (unsigned i = 0; i < prefixes[n]; ++i) {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            ((uint8_t *)dynamic_keymap)[i] = rng;
        }
#ifndef HHKB_JIS
        if (n == 0) vial_storage.data.macro_buffer[0] = 1;
#endif
        cal.rt.act_pm = 650;
        cal.crc16 = hhkb_storage_crc16((uint8_t *)&cal.baseline, sizeof(cal) - 8);
        hhkb_compact_save_cal(&cal);
        uint32_t expected[4][NUM_KEYS];
        memcpy(expected, dynamic_keymap, sizeof(expected));
        vial_keyboard_keymap_save();
        poll();
        assert(c_pack.o == sizes[n]);
        if (n == 0) {
            assert(!strcmp(c_status, "Saved (compressed)"));
            reboot();
            assert(!memcmp(&hhkb_key_overrides[15], &rules[15], sizeof(rules[15])));
            assert(!memcmp(expected, dynamic_keymap, sizeof(expected)) && cal.rt.act_pm == 650);
        } else {
            assert(!strcmp(c_status, "Full: not saved"));
            assert(*c_word(c_active, 2) < sizes[n]);
        }
        hhkb_key_overrides[15].modifiers = 0;
        vial_keyboard_keymap_save();
        poll();
        assert(!strcmp(c_status, "Saved (compressed)"));
        assert(*c_word(c_active, 2) == sizes[n]);
        reboot();
        assert(!hhkb_key_overrides[15].modifiers);
        assert(!memcmp(expected, dynamic_keymap, sizeof(expected)) && cal.rt.act_pm == 650);
    }
}
#endif

int main(int argc, char **argv) {
    if(argc==2) {
        FILE *file=fopen(argv[1],"rb");assert(file);
        assert(fread(memory,1,sizeof(memory),file)==sizeof(memory) && fgetc(file)==EOF);
        fclose(file);
        uint32_t original[1536];memcpy(original,memory,sizeof(memory));
        assert(hhkb_storage_erase_early() && writes==0 && !c_initialized);
        assert(!memcmp(original,memory,sizeof(memory)));
        puts("stock EEPROM backup preserved byte-for-byte");return 0;
    }
#ifdef HHKB_KEY_OVERRIDE_COUNT
    test_override_capacity();
#endif
    assert(hhkb_storage_crc16((const uint8_t *)"123456789",9)==0x29b1);
    uint8_t input[2000],encoded[2100],decoded[2000];
    uint32_t seed=7;
    for(unsigned mode=0;mode<4;++mode) {
        for(unsigned i=0;i<sizeof(input);++i) { seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;input[i]=mode==0?0:mode==1?i%251:mode==2?(seed&3):seed; }
        size_t n=hhkb_pack(input,sizeof(input),encoded,sizeof(encoded));assert(n);
        assert(hhkb_unpack(encoded,n,decoded,sizeof(decoded)) && !memcmp(input,decoded,sizeof(input)));
        uint8_t stepped[2100];
        for(unsigned slice=262;slice<=1048;slice*=2) {
            hhkb_pack_state state={0}; int done;
            do {
                reader_calls=0;
                done=hhkb_pack_step(&state,counted_read,input,sizeof(input),stepped,sizeof(stepped),slice);
                assert(reader_calls<=slice);
            } while(!done);
            assert(done==1 && state.o==n && !memcmp(stepped,encoded,n));
        }
        assert(hhkb_pack(input,sizeof(input),encoded,1)==0);
    }
    defaults();
    for(unsigned value=0;value<4096;++value) {
        unsigned r=c_positions[0][0],c=c_positions[0][1];
        c_cal=cal;c_cal.baseline[c][r]=value;c_cal.peak[c][r]=4095-value;
        uint8_t packed_cal[C_CAL_BYTES];
        for(unsigned i=0;i<C_CAL_BYTES;++i) packed_cal[i]=c_input(C_RAW_BYTES-C_CAL_BYTES+i,NULL);
        hhkb_eeprom_cal_t restored;c_cal_unpack(packed_cal,&restored);
        assert(restored.baseline[c][r]==value && restored.peak[c][r]==4095-value);
    }
    uint8_t bad[]={0x80,0};assert(!hhkb_unpack(bad,2,decoded,3));
    uint8_t truncated[]={3,1};assert(!hhkb_unpack(truncated,2,decoded,4));
    fresh();
    memory[0x300/4]=0xaaaa; memory[0x360/4]=0xcafebabe; memory[0x1000/4]=0x12345678;
    memory[0x1400/4]=0x76543210; memory[0x1350/4]=0xfeedface;
    poll();
    assert(memory[0x300/4]==0xaaaa && memory[0x360/4]==0xcafebabe && memory[0x1000/4]==0x12345678);
    assert(memory[0x1400/4]==0x76543210 && memory[0x1350/4]==0xfeedface);
    assert(c_active==0);assert(!strcmp(c_status,"Saved (compressed)"));
    unsigned packed=*c_word(0,2);printf("%u keys: %u/%u compressed bytes\n",NUM_KEYS,packed,(unsigned)C_RAW_BYTES);
    assert(packed<=C_CAPACITY);
    unsigned before=writes;reboot();assert(!c_pending && !c_packing);poll();assert(writes==before); /* no boot wear */
    assert(cal.led_mode[0]==0xa1 && cal.led_mode[1]==0xf4 && cal.reserved[1]==0xf3);
    for(unsigned i=0;i<NUM_KEYS;++i) assert(cal.baseline[c_positions[i][1]][c_positions[i][0]]==300+i);
    /* Empty matrix cells and the reconstructed CRC must not cause a boot save. */
    bool used[MATRIX_COLS][MATRIX_ROWS]={0};
    for(unsigned i=0;i<NUM_KEYS;++i) used[c_positions[i][1]][c_positions[i][0]]=true;
    for(unsigned c=0;c<MATRIX_COLS;++c) for(unsigned r=0;r<MATRIX_ROWS;++r)
        if(!used[c][r]) { cal.baseline[c][r]=800;cal.peak[c][r]=3200; }
    cal.crc16^=1;hhkb_compact_save_cal(&cal);assert(!c_pending);
    /* Calibration edits abort an in-progress search before committing it. */
    vial_keyboard_keymap_save();vial_keyboard_keymap_poll();assert(c_packing);
    cal.rt.act_pm=725;hhkb_compact_save_cal(&cal);assert(!c_packing && c_pending);
    poll();reboot();assert(cal.rt.act_pm==725);
    cal.rt.act_pm=750;hhkb_compact_save_cal(&cal);poll();
#ifdef HHKB_KEY_OVERRIDE_COUNT
    for (unsigned i = 0; i < HHKB_KEY_OVERRIDE_COUNT; ++i)
        assert(!hhkb_key_overrides[i].modifiers);
    _Static_assert(sizeof(rules) == sizeof(hhkb_key_overrides), "test all override slots");
    memcpy(hhkb_key_overrides, rules, sizeof(rules));
    // VIA defers the snapshot. A previous successful save must not mask the new edit.
    hhkb_compact_override_changed();
    vial_keyboard_storage_changed();
    assert(!strcmp(hhkb_compact_status(), "Pending"));
    vial_keyboard_keymap_save();poll();reboot();
    assert(!memcmp(hhkb_key_overrides, rules, sizeof(rules)));
    // Finishing an older write must not report success for a newer rule.
    hhkb_key_overrides[0].layer = 1;
    vial_keyboard_keymap_save();
    while (c_target < 0) vial_keyboard_keymap_poll();
    hhkb_key_overrides[0] = rules[0];
    hhkb_compact_override_changed();
    vial_keyboard_storage_changed();
    while (c_target >= 0) vial_keyboard_keymap_poll();
    assert(!strcmp(hhkb_compact_status(), "Pending"));
    poll();
    reboot();
    assert(!memcmp(hhkb_key_overrides, rules, sizeof(rules)));
    assert(dynamic_keymap[0][0] == 4 && cal.rt.act_pm == 750);
    for (unsigned i = 0; i < NUM_KEYS; ++i) {
        unsigned row = c_positions[i][0], col = c_positions[i][1];
        assert(cal.baseline[col][row] == 300 + i && cal.peak[col][row] == 2800 + i);
    }
#endif
    /* Every single write boundary of a replacement snapshot. */
    uint32_t saved[1536];memcpy(saved,memory,sizeof(saved));
    for(unsigned cut=0;cut<240;++cut) {
        memcpy(memory,saved,sizeof(saved));budget=-1;reboot();
#ifdef HHKB_KEY_OVERRIDE_COUNT
        hhkb_key_overrides[0].layer = 2;
#endif
        dynamic_keymap[0][0]=0xdeadbeef;cal.rt.act_pm=650;
        vial_storage.data.combos[0].output=42;
        for(unsigned i=0;i<DYNAMIC_KEYMAP_MACRO_BUFFER_SIZE;++i) vial_storage.data.macro_buffer[i]=(i%7)+1;
        hhkb_compact_save_cal(&cal);vial_keyboard_keymap_save();budget=cut;poll();budget=-1;reboot();
        bool newer=dynamic_keymap[0][0]==0xdeadbeef;
#ifdef HHKB_KEY_OVERRIDE_COUNT
        assert(hhkb_key_overrides[0].layer == (newer ? 2 : 0));
        assert(!memcmp(hhkb_key_overrides + 1, rules + 1, sizeof(rules) - sizeof(rules[0])));
#endif
        assert(newer || dynamic_keymap[0][0]==4);
        assert(cal.rt.act_pm==(newer?650:750));
        assert(vial_storage.data.combos[0].output==(newer?42:0));
    }
    /* Pending edits during a write are eventually persisted as a new snapshot. */
    memcpy(memory,saved,sizeof(saved));budget=-1;reboot();poll();
    dynamic_keymap[0][0]=77;vial_keyboard_keymap_save();vial_keyboard_keymap_poll();
    assert(c_packing && hhkb_compact_busy());
    dynamic_keymap[0][0]=88;vial_keyboard_storage_changed();assert(!c_packing && c_pending);
    vial_keyboard_keymap_save();poll();reboot();assert(dynamic_keymap[0][0]==88);
    /* Incompressible data must fail explicitly, without destroying the old record. */
    unsigned rng=123;
    for(unsigned l=0;l<4;++l)for(unsigned k=0;k<NUM_KEYS;++k) {rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;dynamic_keymap[l][k]=rng;}
    vial_keyboard_keymap_save();poll();assert(!strcmp(c_status,"Full: not saved"));
    reboot();assert(dynamic_keymap[0][0]==88);
#ifdef HHKB_KEY_OVERRIDE_COUNT
    assert(!memcmp(hhkb_key_overrides, rules, sizeof(rules)));
#endif
    /* CRC corruption falls back to the previous complete snapshot. */
    poll();int latest=c_active;*c_word(latest,9)^=1;reboot();assert(c_active==1-latest);
    /* Unknown factory bytes and a different layout marker are never overwritten. */
    fresh();memory[0x480/4]=0x11223344;reboot();poll();assert(c_blocked && memory[0x480/4]==0x11223344);
    fresh();memory[0x1700/4]=C_OWNER^1;reboot();poll();assert(c_blocked);
    /* Legacy data must not be imported or changed before an explicit wipe. */
    fresh();legacy(0,4,41);legacy(1,5,42);
    cal.rt.act_pm=625;cal.crc16=hhkb_storage_crc16((uint8_t *)&cal.baseline,sizeof(cal)-8);memcpy(&memory[0x1500/4],&cal,sizeof(cal));
    memcpy(saved,memory,sizeof(saved));reboot();poll();
    assert(c_blocked && dynamic_keymap[0][0]==4 && cal.rt.act_pm==750 && !memcmp(saved,memory,sizeof(saved)));
    assert(hhkb_storage_erase_early());reboot();poll();assert(c_active>=0);
    memcpy(saved,memory,sizeof(saved));
#ifdef HHKB_KEY_OVERRIDE_COUNT
    memcpy(hhkb_key_overrides, rules, sizeof(rules));
    vial_keyboard_keymap_save();
    poll();
    assert(hhkb_compact_reset());
    const hhkb_key_override_t empty[HHKB_KEY_OVERRIDE_COUNT] = {0};
    assert(!memcmp(hhkb_key_overrides, empty, sizeof(empty)));
    reboot();
    assert(!memcmp(hhkb_key_overrides, empty, sizeof(empty)));
#endif
    /* Reset is tombstoned before either snapshot is invalidated. Prepare two
     * committed generations so an interrupted reset cannot resurrect slot 1. */
    memcpy(memory,saved,sizeof(saved));budget=-1;reboot();poll();
    dynamic_keymap[0][0]=43;vial_keyboard_keymap_save();poll();
    dynamic_keymap[0][0]=42;vial_keyboard_keymap_save();poll();
    uint32_t reset_base[1536];memcpy(reset_base,memory,sizeof(memory));
    for(unsigned cut=0;cut<4;++cut) {
        memcpy(memory,reset_base,sizeof(memory));budget=-1;reboot();poll();
        budget=cut;hhkb_compact_reset();budget=-1;reboot();
        bool reset_marked=c_owner_valid() && *c_phys(0x1708)==C_RESET;
        if(reset_marked) assert(dynamic_keymap[0][0]==4);
        poll();reboot();if(reset_marked) assert(dynamic_keymap[0][0]==4);
    }
    for(unsigned cut=0;cut<240;++cut) {
        memcpy(memory,reset_base,sizeof(memory));budget=-1;reboot();poll();
        budget=1;hhkb_compact_reset();budget=-1;reboot();
        budget=cut;poll();budget=-1;reboot();poll();reboot();
        assert(dynamic_keymap[0][0]==4);
    }
    /* Boot-time SW5+SW6 is independent of current matrix geometry and never
     * initializes FreeRTOS or the runtime storage state. */
    fresh();poll();
    dynamic_keymap[0][0]=123;vial_keyboard_keymap_save();poll();
    for(unsigned i=0x700/4;i<0xd00/4;++i) memory[i]=0x51515151;
    for(unsigned i=0x1000/4;i<0x1370/4;++i) memory[i]=0x81818181;
    for(unsigned i=0x1400/4;i<0x1700/4;++i) memory[i]=0x41414141;
    for(unsigned i=0x300/4;i<0x480/4;++i) memory[i]=0x31313131;
    uint32_t compact_base[1536];memcpy(compact_base,memory,sizeof(memory));
    bool ours[1536]={0};
    for(unsigned n=0;n<2;++n)for(unsigned w=0;w<C_SLOT_BYTES/4;++w) ours[c_word(n,w)-memory]=true;
    for(unsigned i=0x1700/4;i<0x170c/4;++i) ours[i]=true;
    /* VIA reset must perform the same physical cleanup as SW5+SW6. */
    assert(vial_keyboard_keymap_reset());
    for(unsigned i=0;i<1536;++i) assert(memory[i]==(ours[i]?0:compact_base[i]));
    reboot();assert(dynamic_keymap[0][0]==4);
    /* Interrupt the runtime reset after its durable marker, including cleanup. */
    for(unsigned cut=1;cut<450;++cut) {
        memcpy(memory,reset_base,sizeof(memory));budget=-1;reboot();poll();
        budget=cut;vial_keyboard_keymap_reset();budget=-1;reboot();
        assert(dynamic_keymap[0][0]==4);
    }
    for(unsigned cut=0;cut<450;++cut) {
        memcpy(memory,compact_base,sizeof(memory));c_initialized=false;
        budget=cut;hhkb_storage_erase_early();budget=-1;
        assert(hhkb_storage_erase_early() && !c_initialized);
        for(unsigned i=0;i<1536;++i) assert(memory[i]==(ours[i]?0:compact_base[i]));
    }
    /* Both old ANSI formats and the JIS format, even when booting the other
     * layout. Factory bytes around each exact record are preserved. */
    static const struct {unsigned off,words;uint32_t magic;} legacy_cases[]={
      {0x600,244,0x314b4d44},{0x9d0,244,0x314b4d44},
      {0x600,320,0x324b4d44},{0xb00,320,0x324b4d44},
      {0x600,316,0x324a4d44},{0xaf0,316,0x324a4d44}};
    for(unsigned n=0;n<6;++n) {
        for(unsigned i=0;i<1536;++i) memory[i]=0x71717171;
        unsigned start=legacy_cases[n].off/4,words=legacy_cases[n].words;
        uint32_t *p=memory+start;
        p[0]=legacy_cases[n].magic;p[1]=13;p[3]=SLOT_COMMIT;p[2]=legacy_hash(p,words-4);
        memcpy(saved,memory,sizeof(memory));
        assert(hhkb_storage_erase_early());
        for(unsigned i=0;i<1536;++i) assert(memory[i]==(i>=start && i<start+words?0:saved[i]));
        // A stale header does not claim PFU bytes whose checksum no longer matches.
        memcpy(memory,saved,sizeof(memory));memory[start+4]^=1;
        memcpy(saved,memory,sizeof(memory));assert(hhkb_storage_erase_early());
        assert(!memcmp(memory,saved,sizeof(memory)));
    }
    for(unsigned kind=0;kind<6;++kind)for(unsigned version=1;version<=2;++version) {
        for(unsigned i=0;i<1536;++i) memory[i]=0x61616161;
        uint32_t *p=memory+0x1500/4;
        static const unsigned old_words[]={62,65,66,66};
        unsigned words=kind<4?old_words[kind]:(kind==4?66:81)+(version==2?3:0);
        p[0]=kind<5?0x484b4341+kind:0x484b4a45;
        if(kind>=4) p[1]=version|((uint32_t)hhkb_storage_crc16((uint8_t *)(p+2),words*4-8)<<16);
        memcpy(saved,memory,sizeof(memory));assert(hhkb_storage_erase_early());
        for(unsigned i=0;i<1536;++i) assert(memory[i]==(i>=0x1500/4 && i<0x1500/4+words?0:saved[i]));
        if(kind>=4) {
            memcpy(memory,saved,sizeof(memory));p[2]^=1;
            memcpy(saved,memory,sizeof(memory));assert(hhkb_storage_erase_early());
            assert(!memcmp(memory,saved,sizeof(memory)));
        }
    }
    /* A scoped combo upgrades an existing compact snapshot without moving calibration. */
    fresh(); poll(); reboot();
    assert(c_image[0] == C_MAGIC && vial_storage.data.combo_scope_magic == 0);
    vial_storage.data.combos[0].input[0] = 4;
    vial_storage.data.combos[0].input[1] = 5;
    vial_storage.data.combos[0].output = 40;
    vial_storage.data.combo_scope_magic = VIAL_COMBO_SCOPE_MAGIC;
    vial_storage.data.combo_layers[0] = 2;
    vial_keyboard_keymap_save(); poll(); reboot();
    assert(c_image[0] == C_SCOPED_MAGIC && vial_storage.data.combo_layers[0] == 2);
    assert(vial_storage.data.combos[0].output == 40 && cal.rt.act_pm == 750);
    vial_storage.data.combo_layers[0] = 0;
    vial_keyboard_keymap_save(); poll(); reboot();
    assert(c_image[0] == C_MAGIC && vial_storage.data.combos[0].input[1] == 5);

    // Explicit modifier-tap tags survive repeated saves and reboot (ANSI/JIS).
    fresh();poll();
    const uint32_t modtaps[]={HT(K_RCTL,K_APP),HT(K_RSFT,K_RGUI),HT(K_A,K_B),HT(MO(1),TG(2))};
    for(unsigned pass=0;pass<3;++pass) {
        for(unsigned i=0;i<4;++i)dynamic_keymap[0][i]=modtaps[(i+pass)%4];
        vial_keyboard_keymap_save();poll();reboot();
        for(unsigned i=0;i<4;++i)assert(dynamic_keymap[0][i]==modtaps[(i+pass)%4]);
    }
    puts("compact EEPROM transactions and early recovery reset passed");
}
