#include <assert.h>
#include "usb_boot_input.h"
#include "thermal_decode.h"
static unsigned events; static int last_key,last_down;
static void key(void *p,uint8_t k,int down) { (void)p; ++events; last_key=k; last_down=down; }
static void mouse(void *p,int x,int y,uint8_t b) { (void)p; assert(x==-128 && y==127 && b==5); }
int main(void) {
    usb_boot_keyboard_t s={0};
    uint8_t r[8]={2,0,4,4};
    assert(usb_boot_keyboard_report(&s,r,8,key,0) && events==2 && last_key==4 && last_down==1);
    assert(usb_boot_keyboard_report(&s,r,8,key,0) && events==2);
    r[2]=1; assert(!usb_boot_keyboard_report(&s,r,8,key,0) && events==2);
    usb_boot_keyboard_reset(&s,key,0); assert(events==4 && last_key==0xe1 && !last_down);
    uint8_t m[]={5,128,127}; assert(usb_boot_mouse_report(m,3,mouse,0));
    assert(!usb_boot_mouse_report(m,2,mouse,0));
    int t=0; assert(intel_dts_decode(100ULL<<16,(1ULL<<31)|(25ULL<<16),&t) && t==75);
    assert(!intel_dts_decode(100ULL<<16,25ULL<<16,&t));
    return 0;
}
