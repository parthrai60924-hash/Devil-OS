#include "usb_desktop_input.h"
#include "usb_boot_input.h"
#include "keyboard.h"
static usb_boot_keyboard_t keyboard;
static char queue[64];
static unsigned head,tail,shift,caps;
static int dx,dy,changed;
static uint8_t buttons;
static char translate(uint8_t k){
    if(k>=4&&k<=29)return (char)((!!shift!=!!caps?'A':'a')+k-4);
    if(k>=30&&k<=39)return (shift?"!@#$%^&*()":"1234567890")[k-30];
    if(k>=45&&k<=56){static const char normal[]="-=[]\\#;'\x60,./",upper[]="_+{}|~:\"~<>?";return (shift?upper:normal)[k-45];}
    switch(k){case 40:return '\n';case 41:return 27;case 42:return '\b';case 43:return '\t';case 44:return ' ';
    case 74:return KEY_HOME;case 75:return KEY_PAGEUP;case 76:return KEY_DELETE;case 77:return KEY_END;case 78:return KEY_PAGEDOWN;
    case 79:return KEY_RIGHT;case 80:return KEY_LEFT;case 81:return KEY_DOWN;case 82:return KEY_UP;default:return 0;}
}
static void key(void *ctx,uint8_t k,int down){
    (void)ctx;
    if(k==0xe1||k==0xe5){unsigned bit=k==0xe1?1:2;if(down)shift|=bit;else shift&=~bit;return;}
    if(!down)return;
    if(k==57){caps^=1;return;}
    char c=translate(k);unsigned next=(head+1)%64;
    if(c&&next!=tail){queue[head]=c;head=next;}
}
static int clamp(int x){return x>32767?32767:x< -32767?-32767:x;}
static void pointer(void *ctx,int x,int y,uint8_t b){
    (void)ctx;dx=clamp(dx+x);dy=clamp(dy+y);buttons=b;changed=1;
}
int usb_desktop_keyboard_report(const uint8_t *p,size_t n){return usb_boot_keyboard_report(&keyboard,p,n,key,0);}
int usb_desktop_mouse_report(const uint8_t *p,size_t n){return usb_boot_mouse_report(p,n,pointer,0);}
char usb_desktop_poll_key(void){if(head==tail)return 0;char c=queue[tail];tail=(tail+1)%64;return c;}
int usb_desktop_poll_mouse(int *x,int *y,uint8_t *b){if(!changed||!x||!y||!b)return 0;*x=dx;*y=dy;*b=buttons;dx=dy=changed=0;return 1;}
void usb_desktop_disconnect(void){usb_boot_keyboard_reset(&keyboard,key,0);shift=0;head=tail=0;dx=dy=0;buttons=0;changed=1;}
