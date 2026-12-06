#include <assert.h>
#include "usb_hid_boot.h"
#include "usb_desktop_input.h"
int main(void){
    uint8_t cfg[]={9,2,25,0,1,1,0,128,50,9,4,0,0,1,3,1,1,0,7,5,0x81,3,8,0,10};
    usb_hid_boot_endpoint ep;
    assert(usb_hid_boot_find(cfg,sizeof cfg,1,&ep)&&ep.endpoint==0x81&&ep.max_packet==8);
    assert(!usb_hid_boot_find(cfg,sizeof cfg-1,1,&ep));
    uint8_t r[8]={2,0,4};
    assert(usb_desktop_keyboard_report(r,8)&&usb_desktop_poll_key()=='A');
    assert(!usb_desktop_poll_key());
    uint8_t m[]={1,254,3};int x,y;uint8_t b;
    assert(usb_desktop_mouse_report(m,3)&&usb_desktop_poll_mouse(&x,&y,&b)&&x==-2&&y==3&&b==1);
    usb_desktop_disconnect();assert(usb_desktop_poll_mouse(&x,&y,&b)&&b==0);
    return 0;
}
