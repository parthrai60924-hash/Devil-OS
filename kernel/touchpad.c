#include "touchpad.h"
void touchpad_sync_reset(touchpad_state *s){s->n=0;s->contact=0;}
void touchpad_reset(touchpad_state *s){touchpad_sync_reset(s);s->x=s->y=0;}
static int clamp(int v){return v>128?128:v< -128?-128:v;}
int touchpad_byte(touchpad_state *s,uint8_t v,int *dx,int *dy,uint8_t *buttons){
    if(!s||!dx||!dy||!buttons)return 0;
    if(!s->n&&(v&0xc0)!=0x80)return 0;
    if(s->n==3&&(v&0xc0)!=0xc0){touchpad_sync_reset(s);if((v&0xc0)==0x80)s->p[s->n++]=v;return 0;}
    s->p[s->n++]=v;if(s->n<6)return 0;s->n=0;
    uint8_t *p=s->p;
    if((p[0]&7)!=(p[3]&7)){s->contact=0;return 0;}
    int x=((p[3]&0x10)<<8)|((p[1]&15)<<8)|p[4];
    int y=((p[3]&0x20)<<7)|((p[1]&0xf0)<<4)|p[5];
    int contact=p[2]>=25;
    *dx=*dy=0;*buttons=(p[0]&3)|((p[0]&4)?1:0);
    if(contact&&s->contact){*dx=clamp((x-s->x)/8);*dy=clamp((s->y-y)/8);}
    s->x=x;s->y=y;s->contact=contact;return 1;
}
