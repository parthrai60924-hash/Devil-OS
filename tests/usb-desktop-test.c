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
    uint8_t shift_key[]={2,0,0,0,0,0,0,0},letter[]={0,0,5,0,0,0,0,0};
    assert(usb_desktop_keyboard_report_source(35,shift_key,8));
    assert(usb_desktop_keyboard_report_source(67,letter,8)&&usb_desktop_poll_key()=='B');
    usb_desktop_disconnect_source(67);
    letter[2]=6;
    assert(usb_desktop_keyboard_report_source(67,letter,8)&&usb_desktop_poll_key()=='C');
    usb_desktop_disconnect_source(35);
    letter[2]=7;
    assert(usb_desktop_keyboard_report_source(67,letter,8)&&usb_desktop_poll_key()=='d');
    uint8_t left[]={1,0,0},right[]={2,0,0};
    assert(usb_desktop_mouse_report_source(35,left,3)&&usb_desktop_mouse_report_source(67,right,3));
    assert(usb_desktop_poll_mouse(&x,&y,&b)&&b==3);
    usb_desktop_disconnect_source(35);
    assert(usb_desktop_poll_mouse(&x,&y,&b)&&b==2);
    return 0;
}
