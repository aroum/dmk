/* Link the actual USB report engine and HHKB module, replacing only host I/O. */
#include <assert.h>
#include <string.h>
#include "usb.h"
#include "app_usb_hid.h"
#include "FreeRTOS.h"
#include "hooks.h"
#include "hold_tap.h"
#undef DMK_HOOK_SUBSCRIBER
#define DMK_HOOK_SUBSCRIBER(name, ...) static const dmk_hook_subscriber_t name __attribute__((used))={__VA_ARGS__}
#define DMK_GESC_SETTINGS_HEADER "ec_settings.h"
#define DMK_GESC_IGNORE hhkb_gesc_ignore
#define DMK_GESC_OVERRIDES hhkb_gesc_overrides
#define DMK_GESC_BEFORE_PRESS_HEADER "hhkb_key_overrides.h"
#define DMK_GESC_BEFORE_PRESS hhkb_cancel_overrides
#include "../../modules/common/grave_escape/grave_escape.c"
#ifdef HHKB_KEY_OVERRIDE_COUNT
#include "../../keyboards/hhkb_pro/modules/key_overrides/hhkb_key_overrides.c"
uint8_t layer;
uint8_t layers_get_active(void) { return layer; }
#endif
TickType_t g_mock_ticks;
static uint8_t ignore_mode, overrides;
static USB_HID_KeyboardReport_TypeDef sent, reports[16];
static unsigned report_count;
uint8_t hhkb_gesc_ignore(void){return ignore_mode;}
uint8_t hhkb_gesc_overrides(void){return overrides;}
bool USB_HID_Init(void){memset(&sent,0,sizeof(sent));report_count=0;return true;}
bool USB_HID_SendReport(const USB_HID_KeyboardReport_TypeDef *r){
 assert(report_count<16);
 reports[report_count++]=*r;
 sent=*r;return true;
}
bool USB_HID_SendConsumerReport(uint16_t usage){(void)usage;return true;}
void keyboard_send_key(uint16_t key,bool down){
    usb_process_key(key,down);
#ifdef HHKB_KEY_OVERRIDE_COUNT
    if (hhkb_override_hooks.key_sent) hhkb_override_hooks.key_sent(key, down);
#endif
}
void keyboard_send_modifier_mask(uint8_t mask,bool down){usb_process_modifiers(mask,down);}
void layers_on(uint8_t l){
#ifdef HHKB_KEY_OVERRIDE_COUNT
    layer = l;
#else
    (void)l;
#endif
}
void layers_off(uint8_t l){
    (void)l;
#ifdef HHKB_KEY_OVERRIDE_COUNT
    layer = 0;
#endif
}
void layers_toggle(uint8_t l){(void)l;}
static void press(void){oneshot_on_key_press(DMK_GESC);assert(grave_escape_process(DMK_GESC,true));}
static void release(void){assert(grave_escape_process(DMK_GESC,false));oneshot_on_tap_key();}
static bool report_contains(const USB_HID_KeyboardReport_TypeDef *r,uint8_t key){
 for(unsigned i=0;i<6;i++)if(r->Keycodes[i]==key)return true;
 return false;
}
static bool contains(uint8_t key){return report_contains(&sent,key);}
#ifdef HHKB_KEY_OVERRIDE_COUNT
static void dispatch(uint32_t key, bool down) {
    if (down) oneshot_on_key_press(key);
    if (!hhkb_override_hooks.process_key(key, down)) {
        if ((key & 0xff000000u) == DMK_MK) {
            usb_process_key_with_modifiers((uint8_t)(key >> 8), (uint8_t)key, down);
        } else if (!hold_tap_process_event(0, 0, key, down)) {
#ifdef MATRIX_REPORT_BATCH
            usb_process_batched_key(key, down);
            usb_flush_batched_keys();
            if (hhkb_override_hooks.key_sent) hhkb_override_hooks.key_sent(key, down);
#else
            keyboard_send_key(key, down);
#endif
        }
    }
    if (!down) oneshot_on_key_release();
}

static void test_composite_keys(void) {
    const uint32_t shortcut = MK(MOD_LCTRL, K_A);
    dispatch(shortcut, true);
    dispatch(K_B, true);
    assert(sent.Modifier == MOD_LCTRL && contains(K_A) && contains(K_B) && !contains(K_LEFT));
    dispatch(K_B, false);
    dispatch(shortcut, false);

    const uint32_t dual_roles[] = {HT(MO(1), K_A), HT(MOD_LSHIFT, K_A)};
    for (unsigned i = 0; i < 2; ++i) {
        const uint32_t key = dual_roles[i];
        report_count = 0;
        dispatch(K_LCTL, true);
        dispatch(K_B, true);
        assert(contains(K_LEFT) && !sent.Modifier);
        dispatch(key, true);
        assert(!contains(K_LEFT) && sent.Modifier == MOD_LCTRL);
        dispatch(key, false);
        assert(report_contains(&reports[report_count - 2], K_A));
        assert(reports[report_count - 2].Modifier == MOD_LCTRL);
        dispatch(K_B, false);

        g_mock_ticks += 1000;
        dispatch(key, true);
        dispatch(K_B, true);
        assert(contains(K_B) && sent.Modifier == MOD_LCTRL);
        dispatch(K_B, false);
        dispatch(key, false);
        dispatch(K_LCTL, false);
        assert(!sent.Modifier && !contains(K_A) && !contains(K_B));
    }
    // Resolved holds can provide the modifier or select the layer for an override.
    const uint32_t ctrl_tap = HT(MOD_LCTRL, K_A);
    g_mock_ticks += 1000;
    report_count = 0;
    dispatch(ctrl_tap, true);
    g_mock_ticks += 1000;
    hold_tap_check_timeouts(g_mock_ticks);
    dispatch(K_B, true);
    assert(contains(K_LEFT) && !sent.Modifier);
    dispatch(K_B, false);
    dispatch(ctrl_tap, false);

    hhkb_key_overrides[0].layer = 1;
    dispatch(dual_roles[0], true);
    g_mock_ticks += 1000;
    hold_tap_check_timeouts(g_mock_ticks);
    dispatch(K_LCTL, true);
    dispatch(K_B, true);
    assert(contains(K_LEFT) && !sent.Modifier);
    dispatch(K_B, false);
    dispatch(K_LCTL, false);
    dispatch(dual_roles[0], false);
    hhkb_key_overrides[0].layer = 0;

    // Quick-tap repeat holds the tap key even after the hold decision is complete.
    report_count = 0;
    dispatch(K_LCTL, true);
    dispatch(ctrl_tap, true);
    dispatch(ctrl_tap, false);
    dispatch(ctrl_tap, true);
    assert(contains(K_A) && !hold_tap_has_active());
    dispatch(K_B, true);
    assert(contains(K_A) && contains(K_B) && sent.Modifier == MOD_LCTRL);
    dispatch(K_B, false);
    dispatch(ctrl_tap, false);
    dispatch(K_LCTL, false);
    report_count = 0;
}

static void test_overrides(void) {
    usb_init();
    oneshot_init();
    const uint8_t inputs[] = {K_B, K_F, K_P, K_N, K_H};
    const uint8_t outputs[] = {K_LEFT, K_RIGHT, K_UP, K_DOWN, K_BSPC};
    for (unsigned i = 0; i < 5; ++i)
        hhkb_key_overrides[i] = (hhkb_key_override_t){MOD_LCTRL, 0, inputs[i], outputs[i]};
    hold_tap_init();
    test_composite_keys();
    dispatch(K_LCTL, true);
    for (unsigned i = 0; i < 5; ++i) {
        report_count = 0;
        dispatch(inputs[i], true);
        assert(report_count == 1 && !sent.Modifier && contains(outputs[i]));
        layer = 2;
        dispatch(inputs[i], false);
        assert(sent.Modifier == MOD_LCTRL && !contains(outputs[i]));
        dispatch(inputs[i], true);
        assert(sent.Modifier == MOD_LCTRL && contains(inputs[i]));
        dispatch(inputs[i], false);
        layer = 0;
    }
    report_count = 0;
    // A duplicate rule has lower priority. Disabling the first exposes the next.
    hhkb_key_overrides[15] = (hhkb_key_override_t){MOD_LCTRL, 0, K_B, K_RIGHT};
    dispatch(K_B, true);
    assert(contains(K_LEFT) && !contains(K_RIGHT));
    hhkb_key_overrides[0].modifiers = 0;
    dispatch(K_B, false);
    assert(!contains(K_LEFT) && sent.Modifier == MOD_LCTRL);
    dispatch(K_B, true);
    assert(contains(K_RIGHT) && !sent.Modifier);
    dispatch(K_B, false);
    hhkb_key_overrides[15].modifiers = 0;
    dispatch(K_B, true);
    assert(contains(K_B) && sent.Modifier == MOD_LCTRL);
    dispatch(K_B, false);
    hhkb_key_overrides[0].modifiers = MOD_LCTRL;
    report_count = 0;
    dispatch(K_LSFT, true);
    dispatch(K_B, true);
    assert(contains(K_B) && sent.Modifier == (MOD_LCTRL | MOD_LSHIFT));
    dispatch(K_B, false);
    dispatch(K_LSFT, false);
    dispatch(K_C, true);
    dispatch(K_B, true);
    assert(contains(K_C) && contains(K_B) && sent.Modifier == MOD_LCTRL);
    dispatch(K_B, false);
    dispatch(K_C, false);
    dispatch(K_LCTL, false);
    report_count = 0;
    dispatch(K_RCTL, true);
    dispatch(K_B, true);
    dispatch(K_P, true);
    assert(contains(K_LEFT) && contains(K_UP) && !sent.Modifier);
    dispatch(K_B, false);
    assert(contains(K_UP) && !contains(K_LEFT) && !sent.Modifier);
    dispatch(K_C, true);
    assert(contains(K_C) && !contains(K_UP) && sent.Modifier == MOD_RCTRL);
    dispatch(K_C, false);
    dispatch(K_B, true);
    dispatch(K_P, false);
    assert(contains(K_LEFT) && !sent.Modifier);
    dispatch(K_RCTL, false);
    dispatch(K_B, false);
    assert(!sent.Modifier && !contains(K_LEFT));
    report_count = 0;
    assert(oneshot_process_event(OS_MOD(MOD_LCTRL), true));
    dispatch(K_B, true);
    assert(contains(K_LEFT) && !sent.Modifier);
    dispatch(K_B, false);
    assert(oneshot_process_event(OS_MOD(MOD_LCTRL), false));
    assert(!sent.Modifier && !contains(K_LEFT));
    dispatch(K_LCTL, true);
    dispatch(K_B, true);
    ignore_mode = 2;
    press();
    assert(!contains(K_LEFT) && contains(K_GRAV) && !sent.Modifier);
    dispatch(K_B, false);
    release();
    assert(sent.Modifier == MOD_LCTRL);
    dispatch(K_LCTL, false);
    assert(!sent.Modifier);
}
#endif

int main(void){
#ifdef HHKB_KEY_OVERRIDE_COUNT
 test_overrides();
#endif
 const uint8_t masks[]={0,0x44,0x11,0x88};
 for(unsigned mode=0;mode<4;mode++)for(unsigned mods=0;mods<256;mods++)for(unsigned weak=0;weak<2;weak++){
  usb_init();oneshot_init();ignore_mode=mode;
  if(weak)usb_process_key_with_modifiers(mods,0,true);else usb_process_modifiers(mods,true);
  // Suppressing modifiers and pressing the key must happen in a single HID report.
  report_count=0;press();
  uint8_t out_key=mods?K_GRAV:K_ESC;
  assert(report_count==1);
  assert(report_contains(&reports[0],out_key));
  assert(reports[0].Modifier==(mods&~masks[mode]));
  assert(usb_get_effective_modifiers()==mods);
  release();assert(sent.Modifier==mods && !contains(K_GRAV) && !contains(K_ESC));
  if(weak)usb_process_key_with_modifiers(mods,0,false);else usb_process_modifiers(mods,false);
  assert(sent.Modifier==0 && usb_get_effective_modifiers()==0);
 }
#ifdef MATRIX_REPORT_BATCH
 // A pending batched key flushes with GUI intact before GUI is suppressed with Grave.
 usb_init();oneshot_init();ignore_mode=3;
 usb_process_modifiers(MOD_LGUI,true);
 usb_process_batched_key(K_A,true);
 report_count=0;press();
 assert(report_count==2);
 assert(reports[0].Modifier==MOD_LGUI && report_contains(&reports[0],K_A) && !report_contains(&reports[0],K_GRAV));
 assert(reports[1].Modifier==0 && report_contains(&reports[1],K_A) && report_contains(&reports[1],K_GRAV));
 release();
 usb_process_key(K_A,false);usb_process_modifiers(MOD_LGUI,false);
 assert(sent.Modifier==0 && !contains(K_A) && !contains(K_GRAV));
#endif
 // Release or press the ignored mod while GESC is down; reference counts stay correct.
 usb_init();ignore_mode=3;usb_process_modifiers(MOD_RGUI,true);press();
 usb_process_modifiers(MOD_RGUI,false);usb_process_modifiers(MOD_LGUI,true);
 usb_process_modifiers(MOD_RSHIFT,true);assert(sent.Modifier==MOD_RSHIFT && contains(K_GRAV));
 ignore_mode=0; // Settings changes take effect on the next GESC press.
 assert(sent.Modifier==MOD_RSHIFT);release();assert(sent.Modifier==(MOD_LGUI|MOD_RSHIFT));
 usb_process_modifiers(MOD_LGUI,false);assert(sent.Modifier==MOD_RSHIFT);
 usb_process_modifiers(MOD_RSHIFT,false);assert(sent.Modifier==0);
 // Multiple GESC bindings share suppression until the final release.
 ignore_mode=3;usb_process_modifiers(MOD_RGUI,true);press();press();release();
 assert(sent.Modifier==0 && contains(K_GRAV));release();assert(sent.Modifier==MOD_RGUI);
 usb_process_modifiers(MOD_RGUI,false);
 // One-Shot GUI must be consumed before suppression is removed: no stuck GUI,
 // and no intermediate report drops GUI without K_GRAV.
 oneshot_init();assert(oneshot_process_event(OS_MOD(MOD_RGUI),true));
 assert(oneshot_process_event(OS_MOD(MOD_RGUI),false));
 report_count=0;press();
 assert(report_count>=1);
 for(unsigned i=0;i<report_count;i++){
  if(!(reports[i].Modifier&MOD_RGUI))assert(report_contains(&reports[i],K_GRAV));
 }
 assert(sent.Modifier==0 && contains(K_GRAV));
 release();assert(!sent.Modifier && !usb_get_effective_modifiers() && !oneshot_has_active());
 // Overrides still choose Escape using the unsuppressed modifier state, in one report.
 overrides=4;usb_process_modifiers(MOD_LGUI,true);
 report_count=0;press();
 assert(report_count==1 && report_contains(&reports[0],K_ESC) && !reports[0].Modifier);
 release();assert(sent.Modifier==MOD_LGUI);
}
