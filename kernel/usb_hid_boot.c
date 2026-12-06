#include "usb_hid_boot.h"
/* Accept only a complete configuration descriptor and alternate setting zero. */
int usb_hid_boot_find(const uint8_t *p,size_t n,uint8_t protocol,usb_hid_boot_endpoint *out){
    if(!p||!out||n<9||p[0]<9||p[1]!=2||(protocol!=1&&protocol!=2))return 0;
    unsigned total=p[2]|(unsigned)p[3]<<8;
    if(total>n||total<p[0])return 0;
    unsigned active=0,number=0;
    usb_hid_boot_endpoint found={0};int have=0;
    for(unsigned i=0;i<total;){
        if(total-i<2||p[i]<2||p[i]>total-i)return 0;
        unsigned len=p[i],type=p[i+1];
        if(type==4){
            if(len<9)return 0;
            active=p[i+3]==0&&p[i+5]==3&&p[i+6]==1&&p[i+7]==protocol;
            number=p[i+2];
        }else if(type==5&&active){
            if(len<7)return 0;
            unsigned m=p[i+4]|(unsigned)p[i+5]<<8;
            if(!have&&(p[i+2]&0x80)&&(p[i+2]&15)&&!(p[i+2]&0x70)&&(p[i+3]&3)==3&&m>= (protocol==1?8u:3u)&&m<=1024&&p[i+6]){
                found=(usb_hid_boot_endpoint){number,p[i+2],p[i+6],protocol,(uint16_t)m};have=1;
            }
        }
        i+=len;
    }
    if(have)*out=found;return have;
}
