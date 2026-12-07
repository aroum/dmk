#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "app_usb_hid.h"
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL() ((void)0)
#define KEYBOARD_REPORT_ENQUEUE_TRIES 8
static bool enabled=true,mounted=true,ready=true;
static bool output_enabled(void) { return enabled; }
#define DMK_USB_HID_OUTPUT_ENABLED output_enabled
static bool alternate(uint8_t id,const uint8_t *p,uint8_t n) { (void)id;(void)p;(void)n;return !enabled; }
#define DMK_ALTERNATE_HID_REPORT alternate
static bool s_output_enabled=true,s_resync_pending,s_output_mouse_pending;
static uint8_t s_latest_mouse_buttons;
static USB_HID_KeyboardReport_TypeDef s_latest_keyboard_report={.ReportID=1};
static uint16_t s_latest_consumer;
typedef struct { uint8_t report_id; USB_HID_KeyboardReport_TypeDef keyboard;uint16_t consumer; } queued_key_report_t;
static void *s_keyboard_queue=(void*)1,*s_usb_task_handle=(void*)2;
static queued_key_report_t queue[32];static unsigned count;
static uint8_t sent_keys[8],sent_mouse[5];static uint16_t sent_consumer;
static unsigned sends;
static bool tud_mounted(void){return mounted;}
static bool tud_suspended(void){return false;}
static bool tud_hid_ready(void){return ready;}
static bool keyboard_power_saving_enabled(void){return true;}
static bool usb_remote_wakeup_enabled(void){return false;}
static void tud_remote_wakeup(void){}
static void usb_keyboard_report_armed(void){}
static void xTaskNotifyGive(void *p){(void)p;}
static unsigned uxQueueMessagesWaiting(void *p){(void)p;return count;}
static void xQueueReset(void *p){(void)p;count=0;}
static int xQueueSend(void *p,const queued_key_report_t *r,unsigned timeout){
 (void)p;(void)timeout;if(count==32)return 0;queue[count++]=*r;return 1;
}
static int xQueuePeek(void *p,queued_key_report_t *r,unsigned timeout){
 (void)p;(void)timeout;if(!count)return 0;*r=queue[0];return 1;
}
static int xQueueReceive(void *p,queued_key_report_t *r,unsigned timeout){
 (void)p;(void)timeout;if(!count)return 0;*r=queue[0];--count;
 memmove(queue,queue+1,count*sizeof(*queue));return 1;
}
static bool tud_hid_keyboard_report(unsigned id,uint8_t mod,const uint8_t *keys){
 assert(id==1);sent_keys[0]=mod;memcpy(sent_keys+2,keys,6);++sends;return true;
}
static bool tud_hid_report(unsigned id,const void *data,unsigned size){
 assert(id==2 && size==2);memcpy(&sent_consumer,data,2);++sends;return true;
}
static bool tud_hid_mouse_report(unsigned id,uint8_t buttons,int8_t x,int8_t y,int8_t wheel,int8_t pan){
 assert(id==3);sent_mouse[0]=buttons;sent_mouse[1]=x;sent_mouse[2]=y;
 sent_mouse[3]=wheel;sent_mouse[4]=pan;++sends;return true;
}
static bool usb_hid_wait_ready(int ms){(void)ms;return mounted && ready;}
static bool usb_hid_complete_send(bool sent){return sent;}
/* PRODUCTION */
static void poll_usb(void) {usb_output_task();usb_keyboard_flush();usb_keyboard_flush();}
int main(void){
 USB_HID_KeyboardReport_TypeDef held={.ReportID=1,.Modifier=2,.Keycodes={4}};
 assert(USB_HID_SendReport(&held));assert(USB_HID_SendConsumerReport(0xe9));
 assert(USB_HID_SendMouseReport(1,12,0,0,0));poll_usb();
 assert(sent_keys[0]==2 && sent_keys[2]==4 && sent_consumer==0xe9 && sent_mouse[0]==1);
 // USB host must receive release on switch, even while BLE is disconnected.
 enabled=false;poll_usb();
 const uint8_t zero[8]={0};assert(!memcmp(sent_keys,zero,8));
 assert(!sent_consumer && !memcmp(sent_mouse,zero,5));
 unsigned before=sends;
 held.Keycodes[0]=5;assert(USB_HID_SendReport(&held));
 assert(USB_HID_SendConsumerReport(0xea));assert(USB_HID_SendMouseReport(2,24,12,1,1));
 poll_usb();assert(sends==before && !count);
 // USB mount/resume callback while BLE selected must also send only releases.
 USB_HID_ResyncKeyboard();poll_usb();assert(!memcmp(sent_keys,zero,8) && !sent_consumer);
 // Busy endpoint retains pending resync. Restore held buttons, not old motion.
 enabled=true;ready=false;poll_usb();assert(s_output_mouse_pending && count==2);
 ready=true;poll_usb();assert(sent_keys[0]==2 && sent_keys[2]==5 && sent_consumer==0xea);
 assert(sent_mouse[0]==2 && !memcmp(sent_mouse+1,zero,4));
 // A routing change after an event was queued cannot leak that event to USB.
 held.Keycodes[0]=6;USB_HID_SendReport(&held);enabled=false;
 before=sends;usb_keyboard_flush();assert(sends==before);
 poll_usb();assert(!memcmp(sent_keys,zero,8));
 return 0;
}
