#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "studio_radio.h"
#include "studio_led.h"
#include "studio_power.h"
#include "studio_behavior.h"
static uint8_t indicator_mode;
static bool custom_indicator_color;
bool studio_indicator_color(uint8_t *hue, uint8_t *saturation) {
    *hue = 0;
    *saturation = 255;
    return custom_indicator_color;
}
static uint16_t layer_state = 1;
static uint16_t default_layer;
uint8_t studio_indicator_mode(void) { return indicator_mode; }
static uint16_t layers_get_state(void) { return layer_state; }
static uint16_t layers_get_default(void) { return default_layer; }
typedef uint32_t TickType_t;
typedef struct { unsigned count,size; uint8_t data[32][16]; } MockQueue;
typedef MockQueue *QueueHandle_t;
typedef void *TaskHandle_t;
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
#define configCPU_CLOCK_HZ 40000000U
#define configTICK_RATE_HZ 1000U
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)
#define DMK_HOOK_SUBSCRIBER(...)
#define HID_KEY_CAPS_LOCK 0x39
static uint32_t ticks;
static bool vbus=true;
static uint8_t stored_slot;
static uint8_t wire[4096];
static unsigned wire_count;
static TickType_t xTaskGetTickCount(void) { return ticks; }
static void vTaskDelay(TickType_t t) { ticks+=t; }
static void xTaskNotifyGive(TaskHandle_t t) { (void)t; }
static int xQueueSend(QueueHandle_t q,const void *p,unsigned wait) {
    (void)wait; if(q->count==32) return 0;
    memcpy(q->data[q->count++],p,q->size); return pdTRUE;
}
static int xQueueReceive(QueueHandle_t q,void *p,unsigned wait) {
    (void)wait; if(!q->count) return 0;
    memcpy(p,q->data[0],q->size); --q->count;
    memmove(q->data,q->data+1,q->count*sizeof(q->data[0])); return pdTRUE;
}
static void xQueueReset(QueueHandle_t q) { q->count=0; }
static void uart_write(uint8_t b) { assert(wire_count<sizeof(wire)); wire[wire_count++]=b; }
bool studio_vbus_present(void) { return vbus; }
uint8_t studio_radio_last_slot(void) { return stored_slot; }
void studio_radio_save_slot(uint8_t s) { assert(s<4); stored_slot=s; }
static uint8_t led_mask,led_color,led_brightness;
static uint32_t led_frame[STUDIO_LED_COUNT];
static uint8_t led_events[STUDIO_LED_COUNT], led_hues[STUDIO_LED_COUNT];
uint8_t studio_indicator_event(unsigned led, uint8_t *hue, uint8_t *saturation) {
    *hue = led_hues[led];
    *saturation = 255;
    return led_events[led];
}
void studio_led_set_frame(const uint32_t colors[STUDIO_LED_COUNT]) {
    led_mask = led_color = led_brightness = 0;
    memcpy(led_frame, colors, sizeof(led_frame));
    for (unsigned led = 0; led < STUDIO_LED_COUNT; ++led) {
        const uint8_t red = colors[led] >> 16, green = colors[led] >> 8, blue = colors[led];
        if (colors[led]) {
            led_mask |= 1U << led;
            led_color = (red ? STUDIO_LED_RED : 0) | (green ? STUDIO_LED_GREEN : 0) | (blue ? STUDIO_LED_BLUE : 0);
            led_brightness = red ? red : green ? green : blue;
        }
    }
}
void studio_led_set_brightness(uint8_t mask, uint8_t color, uint8_t brightness) {
    led_mask = mask;
    led_color = color;
    led_brightness = brightness;
}
void studio_led_set(uint8_t mask,uint8_t color) { studio_led_set_brightness(mask, color, 255); }
static bool sleep_wanted, sleep_ready;
bool studio_power_sleep_requested(void) { return sleep_wanted && !vbus; }
void studio_power_request_sleep(void) { sleep_wanted=true; }
void studio_power_activity(void) { sleep_wanted=false; sleep_ready=false; }
void studio_power_radio_asleep(bool asleep) { sleep_ready=asleep; }
void studio_power_diagnostics(uint8_t data[4]) { memset(data,0,4); data[0]=sleep_ready; }
/* PRODUCTION */
static MockQueue report_queue,control_queue;
static void reset(void) {
    ticks=10000;sleep_wanted=sleep_ready=false;radio_sleep_state=RADIO_AWAKE;vbus=true;manual_bt_output=false;route_to_radio=false;
    radio_present=true;radio_connected=false;radio_passcode=false;
    radio_advertising=false;pairing_requested=false;paired_slots_known=true;paired_slots_refresh=false;
    paired_slots=15;active_slot=selected_slot=0xff;stored_slot=0;
    pairing_until=0;last_connect_attempt=0;profile_request.slot=0;resync_pending=false;
    rx_tail=rx_head=0;wire_count=0;
    report_queue=(MockQueue){.size=sizeof(radio_report_t)};
    control_queue=(MockQueue){.size=sizeof(uint16_t)};
    reports=&report_queue;controls=&control_queue;
    for(unsigned i=0;i<3;++i) memset(current[i].payload,0,8);
}
static void state(uint8_t sub,uint8_t value) {
    studio_radio_parser_t p={.used=4,.body={4,6,sub,value}}; process_reply(&p);
}
static void action(uint16_t key) {
    assert(process_profile_key(key,true));service_controls();
}
static void expect_command(uint8_t sub,uint8_t slot) {
    const uint8_t expect[]={0xFD,4,4,1,sub,slot};
    assert(wire_count>=sizeof(expect));
    assert(!memcmp(wire+wire_count-sizeof(expect),expect,sizeof(expect)));
}
int main(void) {
    reset();
    radio_worker = &control_queue;
    assert(!studio_radio_profile_action(0, false));
    assert(!studio_radio_profile_action(5, true));
    assert(studio_radio_profile_action(3, false));
    assert(studio_radio_selected_profile() == 1); // Wait for the radio task.
    service_controls();
    expect_command(0, 3);
    assert(studio_radio_selected_profile() == 3);
    assert(studio_radio_connected_profile() == 0);
    state(2, 0);
    assert(studio_radio_connected_profile() == 3);

    reset();
    assert(studio_radio_profile_action(2, true));
    service_controls();
    assert(pairing_requested);
    assert(studio_radio_selected_profile() == 2);

    reset();
    profile_display_until = battery_display_until = 0;
    indicator_mode = STUDIO_LED_MODE_LAYER;
    drive_led_display(ticks);
    assert(led_mask == 0); // Implicit base layer 0.
    layer_state = (1U << 0) | (1U << 1);
    drive_led_display(ticks);
    assert(led_mask == 15);
    layer_state = (1U << 0) | (1U << 2);
    drive_led_display(ticks);
    assert(led_mask == 15); // Remapped Fn works on layer 2.
    default_layer = 1U << 1;
    layer_state = default_layer;
    drive_led_display(ticks);
    assert(led_mask == 0); // DF(1) alone is the base.
    layer_state |= 1U << 2;
    drive_led_display(ticks);
    assert(led_mask == 15);
    layer_state = default_layer;
    drive_led_display(ticks);
    assert(led_mask == 0);
    indicator_mode = STUDIO_LED_MODE_ALT_BASE;
    drive_led_display(ticks);
    assert(led_mask == 15 && led_color == STUDIO_LED_BLUE);
    custom_indicator_color = true;
    drive_led_display(ticks);
    assert(led_mask == 15 && led_frame[0] == 0xFF0000);
    pairing_until = ticks + 500;
    display_color = STUDIO_LED_WHITE;
    drive_led_display(0);
    assert(led_mask == 15 && led_color == STUDIO_LED_WHITE);
    led_events[0] = STUDIO_LED_EVENT_DEFAULT_2;
    led_events[1] = STUDIO_LED_EVENT_LAYER;
    led_events[2] = STUDIO_LED_EVENT_CAPS;
    led_events[3] = STUDIO_LED_EVENT_HEARTBEAT;
    led_hues[1] = 128; // Cyan.
    caps_lock = true;
    default_layer = 1U << 2;
    layer_state = default_layer | (1U << 1);
    drive_led_display(0);
    assert(led_mask == 15 && led_color == STUDIO_LED_WHITE); // Pairing overrides every LED.
    drive_led_display(250);
    assert(led_mask == 0); // Background must stay dark during the off half of the blink.
    pairing_until = 0;
    drive_led_display(0);
    assert(led_mask == 7);
    assert(led_frame[0] == 0xFF0000 && led_frame[1] == 0x00FFFF && led_frame[2] == 0xFF0000);
    drive_led_display(500);
    assert(led_mask == 15);
    default_layer = 1U << 1;
    drive_led_display(500);
    assert(led_mask == 14); // DF(1) does not trigger the DF(2) indicator.
    caps_lock = false;
    memset(led_events, 0, sizeof(led_events));
    custom_indicator_color = false;
    indicator_mode = STUDIO_LED_MODE_CAPS;
    default_layer = 0;
    layer_state = 1;

    // A USB cable to a second host must not win over explicit BLE selection.
    for(uint8_t slot=1;slot<=4;++slot) {
        reset();action((uint16_t)(0x7e01+slot));expect_command(0,slot);
        assert(!studio_radio_usb_enabled() && current_slot()==slot-1 && stored_slot==slot-1);
        const uint8_t key[]={2,0,4,0,0,0,0,0};
        assert(studio_radio_hid(1,key,8));assert(reports->count==0); // no USB fallback
        state(2,0xEE);route_reports();assert(radio_connected); // trailing status byte is NOT a slot
        assert(current_slot()==slot-1);
        assert(wire[wire_count-24]==0xFD); // keyboard+mouse+consumer snapshot
    }
    // The stop delay must not consume the profile indication. All N breathing
    // cycles must start when the select command is sent, including profile 1.
    for(uint8_t slot=1;slot<=4;++slot) {
        reset();action((uint16_t)(0x7e01+slot));
        drive_led_display(ticks + 375);
        assert(led_mask==15 && led_color==profile_color(slot-1));
        // N breathing cycles (fade in + fade out), then off.
        for(unsigned breath=0;breath<slot;++breath) {
            drive_led_display(ticks + 375);            // mid-breath: fading
            assert(led_mask==15 && led_brightness>0);
            ticks += 750;                              // next breath / past end
        }
        drive_led_display(ticks); assert(led_mask==0); // off after N breaths
    }
    // USB connect/select shows a single white breath, then goes dark (stock),
    // instead of a steady white while USB is the output.
    reset(); profile_display_until=0; battery_display_until=0; caps_lock=caps_lock_pending=false;
    power_source_changed(true);
    assert(studio_radio_usb_enabled());
    drive_led_display(ticks + 100);
    assert(led_mask==15 && led_color==STUDIO_LED_WHITE);
    drive_led_display(ticks+375); // mid-breath: fading white
    assert(led_mask==15 && led_color==STUDIO_LED_WHITE && led_brightness>0);
    drive_led_display(ticks+750); // past the single breath
    assert(led_mask==0);          // dark, no steady white
    // Toggle from BLE back to USB breathes white once too, then goes dark.
    reset(); profile_display_until=0; caps_lock=caps_lock_pending=false; manual_bt_output=true;
    action(0x7e10); assert(studio_radio_usb_enabled());
    drive_led_display(ticks + 375); assert(led_mask==15 && led_color==STUDIO_LED_WHITE);
    drive_led_display(ticks+750); assert(led_mask==0);
    // Toggle to USB, then back to the SAME profile, including when disconnected.
    reset();action(0x7e04);state(2,0);state(5,15);
    action(0x7e10);assert(studio_radio_usb_enabled() && current_slot()==2);
    action(0x7e10);expect_command(0,3);assert(!studio_radio_usb_enabled());
    // Cycling resolves once, not once in the key hook and again in the task.
    reset();selected_slot=0;action(0x7e0f);expect_command(0,2);assert(selected_slot==1);
    state(5,15);selected_slot=3;action(0x7e0f);expect_command(0,1);
    // Pair 2 followed by Select 1 must cancel pairing and return to a known
    // bond even before the asynchronous mask-refresh reply arrives.
    reset();paired_slots=1;action(0x7e07);expect_command(2,2);
    assert(pairing_requested && selected_slot==1 && paired_slots_known && paired_slots_refresh);
    action(0x7e02);expect_command(0,1);
    assert(!pairing_requested && selected_slot==0 && !studio_radio_usb_enabled());
    // A connect notification also must not revoke already known bonds.
    reset();paired_slots=3;selected_slot=0;state(2,0);
    action(0x7e03);expect_command(0,2);assert(selected_slot==1);
    // Bonded switching and pairing send the select/pair command directly
    // (after releasing the old host), with no stop [1,6] first. The stock
    // nRF select/pair handles the disconnect+reconnect/advertise transition
    // itself; a preceding stop leaves the radio advertising stopped.
    reset();paired_slots=3;selected_slot=0;radio_connected=true;manual_bt_output=true;wire_count=0;
    action(0x7e03); // Select BLE2 from a live BLE1 link
    const uint8_t select2[]={0xFD,4,4,1,0,2};
    assert(wire_count==24+sizeof(select2) && !memcmp(wire+24,select2,sizeof(select2)));
    assert(selected_slot==1 && !radio_connected && !pairing_requested);
    reset();paired_slots=1;radio_connected=true;manual_bt_output=true;wire_count=0;
    action(0x7e07); // Pair BLE2 from a live BLE1 link
    const uint8_t pair2[]={0xFD,4,4,1,2,2};
    assert(wire_count==24+sizeof(pair2) && !memcmp(wire+24,pair2,sizeof(pair2)));
    assert(pairing_requested && selected_slot==1);
    // Selecting profile X while profile Y is pairing cancels the pairing and
    // selects X, in every slot/direction combination.
    for(uint8_t y=1;y<=4;++y) {
        for(uint8_t x=1;x<=4;++x) {
            if(x==y) continue;
            reset();paired_slots=15;
            action((uint16_t)(0x7e05+y)); // Pair Y
            assert(pairing_requested && selected_slot==y-1);
            action((uint16_t)(0x7e01+x)); // Select X cancels pairing
            expect_command(0,x);
            assert(!pairing_requested && selected_slot==x-1);
        }
    }
    // Pairing the already-connected profile must not forget its bond: the
    // pending mask refresh keeps the known bond, so a later Select of the same
    // profile reconnects it. The bond is only replaced by a real pairing.
    reset();paired_slots=1;selected_slot=0;radio_connected=true;active_slot=0;manual_bt_output=true;wire_count=0;
    action(0x7e06); // Pair BLE1 while BLE1 is connected
    assert(pairing_requested && selected_slot==0 && paired_slots_refresh);
    state(5,1);     // nRF still reports the single bond present (free entry used)
    assert(paired_slots==1);
    action(0x7e02); // Select BLE1 cancels pairing and reconnects the saved bond
    expect_command(0,1);
    assert(!pairing_requested && selected_slot==0);
    state(2,0);     // reconnection completes on profile 1
    assert(radio_connected && active_slot==0);
    // The bond also survives before the async mask-refresh reply arrives.
    reset();paired_slots=1;selected_slot=0;radio_connected=true;active_slot=0;manual_bt_output=true;wire_count=0;
    action(0x7e06); // Pair BLE1
    action(0x7e02); // Select BLE1 immediately (mask refresh not yet answered)
    expect_command(0,1);
    assert(!pairing_requested && selected_slot==0 && paired_slots==1);
    // Selecting an EMPTY profile while a bonded profile is pairing also
    // cancels the pairing and stops, never sending an invalid empty select.
    reset();paired_slots=1;wire_count=0;
    action(0x7e06); // Pair BLE1 (bonded)
    assert(pairing_requested);
    wire_count=0;
    action(0x7e03); // Select BLE2 (empty) cancels pairing
    const uint8_t empty_stop[]={0xFD,3,4,1,6};
    assert(wire_count==sizeof(empty_stop) && !memcmp(wire,empty_stop,sizeof(empty_stop)));
    assert(!pairing_requested && selected_slot==1);
    // Empty selection matches Hybrid user intent: cancel current pairing,
    // switch the output/remembered profile/LED, but never pair or send an
    // invalid empty-bond select to the stock radio. Exercise all four slots.
    for(uint8_t slot=1;slot<=4;++slot) {
        reset();paired_slots=(uint8_t)(15U & ~(1U << (slot-1)));
        action((uint16_t)(0x7e05+slot));expect_command(2,slot);
        radio_passcode=true;wire_count=0;
        action((uint16_t)(0x7e01+slot));
        const uint8_t stop[]={0xFD,3,4,1,6};
        assert(wire_count==sizeof(stop) && !memcmp(wire,stop,sizeof(stop)));
        assert(!pairing_requested && !radio_passcode && !radio_advertising && !radio_connected);
        assert(!studio_radio_usb_enabled() && current_slot()==slot-1 && stored_slot==slot-1);
        drive_led_display(ticks + 375);assert(led_mask==15 && led_color==profile_color(slot-1));
        ticks+=61000;reconnect_if_needed(ticks);assert(!profile_request.slot);
        assert(studio_radio_hid(1,(const uint8_t[8]){0,0,4},8));
        assert(reports->count==0); // no USB fallback or disconnected BLE traffic
        action(0x7e10);assert(studio_radio_usb_enabled());
        action(0x7e10);assert(!studio_radio_usb_enabled() && current_slot()==slot-1);
        assert(!radio_advertising && !pairing_requested);
        action(0x7e0d);expect_command(2,slot); // Pair Last uses selected empty slot
    }
    // Even from a live BLE host, selecting empty profile 2 releases the old
    // host, then stops it. No pair or select command may follow the stop.
    reset();paired_slots=1;selected_slot=0;radio_connected=true;manual_bt_output=true;
    action(0x7e03);
    const uint8_t stop[]={0xFD,3,4,1,6};
    assert(wire_count==24+sizeof(stop) && !memcmp(wire+24,stop,sizeof(stop)));
    assert(selected_slot==1 && !radio_connected && !pairing_requested);
    // A fresh mask can enable a later ordinary Select without re-pairing.
    state(5,3);action(0x7e03);expect_command(0,2);
    // Delayed radio/bond discovery keeps a pending explicit request intact.
    reset();radio_present=false;paired_slots_known=false;action(0x7e05);
    assert(profile_request.slot==4);radio_present=true;state(5,15);handle_profile_request(ticks);
    expect_command(0,4);
    // USB selection cancels an unresolved request, rather than switching back later.
    reset();manual_bt_output=true;paired_slots_known=false;request_profile(4,false);
    action(0x7e10);state(5,15);handle_profile_request(ticks);
    assert(!profile_request.slot && studio_radio_usb_enabled());
    // Battery boot / cable removal use saved profile; returning USB follows Hybrid.
    reset();stored_slot=2;vbus=false;reconnect_if_needed(ticks);handle_profile_request(ticks);
    expect_command(0,3);assert(!manual_bt_output && !studio_radio_usb_enabled());
    state(2,0);state(5,15);vbus=true;power_source_changed(true);
    assert(studio_radio_usb_enabled() && !radio_connected);
    vbus=false;power_source_changed(false);handle_profile_request(ticks);expect_command(0,3);
    action(0x7e10);assert(!studio_radio_usb_enabled() && !manual_bt_output);
    // USB -> explicit BLE -> unplug USB must keep the live link and held HID
    // state on every profile; no stop/select or release reports are permitted.
    for (unsigned slot=1; slot<=4; ++slot) {
        reset(); stored_slot=selected_slot=(uint8_t)(slot-1);
        assert(studio_radio_usb_enabled());
        action(0x7e10);expect_command(0,(uint8_t)slot);
        state(2,0);route_reports();
        const uint8_t held[]={2,0,4,0,0,0,0,0};
        assert(studio_radio_hid(1,held,8));route_reports();wire_count=0;
        vbus=false;power_source_changed(false);
        assert(!profile_request.slot); // old code restarts (and disconnects) the live profile
        assert(radio_connected && active_slot==slot-1 && selected_slot==slot-1);
        assert(!studio_radio_usb_enabled() && !memcmp(current[0].payload,held,8));
        handle_profile_request(ticks);route_reports();assert(wire_count==0);
        const uint8_t released[8]={0};studio_radio_hid(1,released,8);route_reports();
        assert(wire_count==11 && radio_connected); // subsequent typing still routes to BLE
        wire_count=0;action(0x7e10); // no USB destination on battery; retain BLE now
        assert(radio_connected && !manual_bt_output && wire_count==0);
        vbus=true;power_source_changed(true);assert(studio_radio_usb_enabled());
        action(0x7e10);expect_command(0,(uint8_t)slot); // same profile still selectable
    }
    // An idle timeout accrued on USB must not trigger immediate battery sleep.
    reset();manual_bt_output=true;selected_slot=0;radio_connected=true;
    sleep_wanted=true;ticks+=120000;vbus=false;power_source_changed(false);
    assert(!sleep_wanted && !sleep_ready && !service_radio_sleep(ticks));
    assert(radio_connected && !profile_request.slot && wire_count==0);
    // Keep connection attempts, passcodes and explicit requests already in flight.
    reset();vbus=false;radio_advertising=true;power_source_changed(false);
    assert(!profile_request.slot && radio_advertising && wire_count==0);
    reset();vbus=false;radio_passcode=true;power_source_changed(false);
    assert(!profile_request.slot && radio_passcode && wire_count==0);
    reset();vbus=false;pairing_requested=true;power_source_changed(false);
    assert(!profile_request.slot && pairing_requested && wire_count==0);
    reset();vbus=false;request_profile(4,true);power_source_changed(false);
    assert(profile_request.slot==4 && profile_request.pair && wire_count==0);
    // Reattaching with an explicit BLE preference also preserves the link.
    reset();vbus=true;manual_bt_output=true;radio_connected=true;power_source_changed(true);
    assert(radio_connected && !studio_radio_usb_enabled() && wire_count==0);
    // Disconnect retries the selected slot, but does not disturb live advertising/pairing.
    reset();manual_bt_output=true;selected_slot=3;state(4,0);reconnect_if_needed(ticks);
    handle_profile_request(ticks);expect_command(0,4);
    state(5,15);ticks+=5000;reconnect_if_needed(ticks);assert(!profile_request.slot);
    state(4,0);reconnect_if_needed(ticks);assert(profile_request.slot==4);
    profile_request.slot=0;pairing_requested=true;pairing_until=ticks+30000;
    reconnect_if_needed(ticks);assert(!profile_request.slot);
    // Sleep releases all reports then uses the proven non-erasing disconnect.
    for (unsigned slot=0; slot<4; ++slot) {
        reset();vbus=false;selected_slot=stored_slot=slot;radio_connected=true;
        sleep_wanted=true;
        assert(service_radio_sleep(ticks));
        assert(wire_count==24+sizeof(stop) && !memcmp(wire+24,stop,sizeof(stop)));
        assert(!sleep_ready && radio_sleep_state==RADIO_SLEEP_SETTLING);
        const unsigned stopped=wire_count;
        ticks+=349;assert(service_radio_sleep(ticks) && !sleep_ready);
        ticks+=1;assert(service_radio_sleep(ticks) && sleep_ready);
        ticks+=61000;reconnect_if_needed(ticks);assert(!profile_request.slot);
        assert(service_radio_sleep(ticks) && wire_count==stopped);
        assert(paired_slots==15 && selected_slot==slot && stored_slot==slot);
        studio_power_activity();assert(!service_radio_sleep(ticks));
        handle_profile_request(ticks);expect_command(0,(uint8_t)(slot+1));
        assert(!pairing_requested && !sleep_ready && radio_sleep_state==RADIO_AWAKE);
    }
    // A key during the 350 ms handoff cancels STOP and reconnects normally.
    reset();vbus=false;selected_slot=1;sleep_wanted=true;
    assert(service_radio_sleep(ticks));studio_power_activity();
    assert(!service_radio_sleep(ticks) && !sleep_ready);
    handle_profile_request(ticks);expect_command(0,2);
    // Explicit profile/pair controls supersede sleep rather than restoring old selection.
    reset();vbus=false;selected_slot=0;sleep_wanted=true;service_radio_sleep(ticks);
    ticks+=350;service_radio_sleep(ticks);action(0x7e04);expect_command(0,3);
    assert(!sleep_ready && radio_sleep_state==RADIO_AWAKE && selected_slot==2);
    sleep_wanted=true;service_radio_sleep(ticks);ticks+=350;service_radio_sleep(ticks);
    action(0x7e07);expect_command(2,2);assert(pairing_requested && !sleep_ready);
    // USB insertion wakes into USB when that is the user's output preference.
    reset();vbus=false;selected_slot=0;sleep_wanted=true;service_radio_sleep(ticks);
    ticks+=350;service_radio_sleep(ticks);vbus=true;power_source_changed(true);
    assert(!service_radio_sleep(ticks) && !profile_request.slot && studio_radio_usb_enabled());
    // Empty profiles remain selected and never start pairing after wake.
    reset();vbus=false;paired_slots=1;selected_slot=2;sleep_wanted=true;
    service_radio_sleep(ticks);ticks+=350;service_radio_sleep(ticks);
    studio_power_activity();service_radio_sleep(ticks);wire_count=0;handle_profile_request(ticks);
    assert(wire_count==sizeof(stop) && !memcmp(wire,stop,sizeof(stop)) && !pairing_requested);
    // Pending selection, unknown bonds and pairing must complete before sleep.
    reset();vbus=false;sleep_wanted=true;paired_slots_known=false;
    assert(!service_radio_sleep(ticks) && !sleep_ready && wire_count==0);
    paired_slots_known=true;pairing_requested=true;assert(!service_radio_sleep(ticks));
    pairing_requested=false;profile_request.slot=2;assert(!service_radio_sleep(ticks));
    // A live/advertising status after settle aborts STOP; it is not an ACK.
    reset();vbus=false;sleep_wanted=true;service_radio_sleep(ticks);state(0,0);
    ticks+=350;assert(!service_radio_sleep(ticks) && !sleep_ready && !sleep_wanted);
    // The remappable Sleep action requests weak sleep, not radio power-off/erase.
    reset();vbus=false;action(0x7e0c);assert(sleep_wanted && wire_count==0);
    // Full FIFO preserves fast passkey entry (including repeated digits/backspace).
    reset();manual_bt_output=true;radio_passcode=true;
    const uint16_t keys[]={0x1e,0x1e,0x2a,0x1f,0x20,0x21,0x22,0x23};
    for(unsigned i=0;i<8;++i) on_key_sent(keys[i],true);
    assert(controls->count==8);service_controls();assert(wire_count==40);
    for(unsigned i=0;i<8;++i) {
        const uint8_t expect[]={0xFD,3,4,5,(uint8_t)keys[i]};
        assert(!memcmp(wire+5*i,expect,5));
    }
    // Reconnect replays key/button STATE but never pointer displacement.
    reset();manual_bt_output=true;
    const uint8_t mouse[]={1,12,13,1,2};assert(studio_radio_hid(3,mouse,5));
    state(2,0);route_reports();assert(wire_count==24);
    const uint8_t mouse_state[]={0xFD,6,2,1,0,0,0,0};
    assert(!memcmp(wire+11,mouse_state,8));
    // BLE Caps Lock LED mirrors the keypress with the macOS timing emulated:
    // activation (off->on) waits 75 ms, a faster tap is discarded, and
    // deactivation (on->off) is instant. USB stays authoritative via SET_REPORT.
    reset(); caps_lock = caps_lock_pending = false; profile_display_until = 0; battery_display_until = 0; vbus = false;
    on_key_sent(HID_KEY_CAPS_LOCK, true); // press: activation is held
    assert(caps_lock_pending && !caps_lock);
    service_caps_lock_delay(ticks); assert(!caps_lock);       // before the 75 ms window
    ticks += 75; service_caps_lock_delay(ticks); assert(caps_lock && !caps_lock_pending);
    drive_led_display(ticks); assert(led_mask == 15 && led_color == STUDIO_LED_YELLOW);
    on_key_sent(HID_KEY_CAPS_LOCK, true); // press while on: instant off
    assert(!caps_lock);
    drive_led_display(ticks); assert(led_mask == 0);
    on_key_sent(HID_KEY_CAPS_LOCK, true); // quick tap is discarded
    assert(caps_lock_pending);
    on_key_sent(HID_KEY_CAPS_LOCK, false);
    ticks += 75; service_caps_lock_delay(ticks); assert(!caps_lock && !caps_lock_pending);
    // USB mode ignores local mirroring (the USB SET_REPORT hook is authoritative).
    reset(); caps_lock = caps_lock_pending = false; vbus = true;
    on_key_sent(HID_KEY_CAPS_LOCK, true);
    assert(!caps_lock_pending && !caps_lock);
    // USB mode: the hid_led_change hook sets Caps Lock from the LED report.
    on_hid_led_change(0x02); assert(caps_lock);
    on_hid_led_change(0x00); assert(!caps_lock);
    caps_lock = caps_lock_pending = false;
    // Passcode enter/exit reply (cmd 5) toggles the passcode state and requests
    // a held-state resync.
    reset();
    { studio_radio_parser_t p = {.used = 3, .body = {4, 5, 1}}; process_reply(&p); }
    assert(radio_passcode && resync_pending);
    { studio_radio_parser_t p = {.used = 3, .body = {4, 5, 0}}; process_reply(&p); }
    assert(!radio_passcode);
    // drain_rx assembles a complete frame from the RX ring and dispatches it.
    reset();
    const uint8_t frame[] = {0xFA, 4, 4, 6, 5, 3}; // mask reply: paired mask 3
    rx_tail = 0; rx_head = (uint8_t)sizeof(frame);
    for (unsigned i = 0; i < sizeof(frame); ++i)
        rx[i] = (radio_byte_t){.cycle = 10000U + i, .value = frame[i], .generation = 0};
    drain_rx();
    assert(paired_slots == 3 && paired_slots_known);
    // A UART-error generation change mid-frame re-syncs the parser, so a later
    // complete frame still decodes instead of corrupting the stream.
    reset();
    const uint8_t partial[] = {0xFA, 4, 4};
    rx_tail = 0; rx_head = (uint8_t)sizeof(partial);
    for (unsigned i = 0; i < sizeof(partial); ++i)
        rx[i] = (radio_byte_t){.cycle = 20000U + i, .value = partial[i], .generation = 0};
    const uint8_t frame2[] = {0xFA, 4, 4, 6, 5, 2}; // mask reply: paired mask 2
    rx_head = (uint8_t)(sizeof(partial) + sizeof(frame2));
    for (unsigned i = 0; i < sizeof(frame2); ++i)
        rx[sizeof(partial) + i] = (radio_byte_t){.cycle = 30000U + i, .value = frame2[i], .generation = 1};
    drain_rx();
    assert(paired_slots == 2);
    // Reconnect retry boundaries: 60 s while advertising, 5 s while disconnected.
    reset(); manual_bt_output = true; selected_slot = 0; paired_slots = 1; radio_advertising = true;
    ticks = 59999; reconnect_if_needed(ticks); assert(!profile_request.slot);
    ticks = 60000; reconnect_if_needed(ticks); assert(profile_request.slot == 1);
    reset(); manual_bt_output = true; selected_slot = 0; paired_slots = 1;
    ticks = 4999; reconnect_if_needed(ticks); assert(!profile_request.slot);
    ticks = 5000; reconnect_if_needed(ticks); assert(profile_request.slot == 1);
    // A connect/reconnect event flashes the LED in the connected profile color;
    // a redundant connected status while already connected does not re-flash.
    reset(); paired_slots = 3; selected_slot = 1; wire_count = 0;
    state(2, 0); // connected on BLE2
    assert(radio_connected && active_slot == 1);
    assert(profile_display_until == ticks + 3000);
    drive_led_display(ticks + 375); assert(led_mask == 15 && led_color == profile_color(1));
    profile_display_until = 0;
    state(2, 0); // redundant connected status
    assert(!profile_display_until);
#ifdef STUDIO_RADIO_DIAGNOSTICS
    // Read-only trace excludes passkey/HID content and reports ring loss.
    reset();radio_event_total=0;
    paired_slots=1;state(5,1);action(0x7e07);
    uint8_t req[32]={8,0,72,0},reply[32]={8,0,72};
    const unsigned tx_before=wire_count;
    const uint32_t total_before=radio_event_total;
    studio_radio_diagnostics(req,reply);
    assert(reply[3]==1 && reply[6]==1 && reply[7]==2 && (reply[5]&16));
    assert(reply[27]==0xA0 && reply[28]==0);
    assert(wire_count==tx_before && radio_event_total==total_before);
    send_passkey(0x1e); // must NOT log the typed digit
    assert(radio_event_total==total_before);
    req[3]=1;req[4]=1;studio_radio_diagnostics(req,reply);
    assert(reply[5]==1 && reply[14]==8 && reply[15]==4 && reply[16]==4 && reply[17]==6); // inbound frame trace
    req[4]=2;studio_radio_diagnostics(req,reply);
    assert(reply[5]==1 && reply[14]==3 && reply[15]==5 && reply[16]==1); // link-state
    for(unsigned i=0;i<70;++i) state(5,1);
    studio_radio_diagnostics(req,reply);assert(reply[5]==2);
    req[4]=0;studio_radio_diagnostics(req,reply);assert(reply[5]==0);
#endif
    return 0;
}
