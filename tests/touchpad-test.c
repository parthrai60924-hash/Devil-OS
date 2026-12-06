#include <assert.h>
#include "touchpad.h"
static void send(touchpad_state *s,const uint8_t *p,int *x,int *y,uint8_t *b){
    for(unsigned i=0;i<5;i++)assert(!touchpad_byte(s,p[i],x,y,b));
    assert(touchpad_byte(s,p[5],x,y,b));
}
int main(void){
    touchpad_state s;touchpad_reset(&s);
    int x,y;uint8_t b;
    uint8_t a[]={0x80,0x12,50,0xc0,20,30};
    send(&s,a,&x,&y,&b);assert(!x&&!y&&!b);
    a[4]+=16;a[5]-=8;a[0]|=1;a[3]|=1;
    send(&s,a,&x,&y,&b);assert(x==2&&y==1&&b==1);
    a[2]=0;send(&s,a,&x,&y,&b);assert(!x&&!y);
    a[2]=50;a[4]+=80;send(&s,a,&x,&y,&b);assert(!x&&!y);
    touchpad_sync_reset(&s);assert(!touchpad_byte(&s,0,&x,&y,&b));
    return 0;
}
