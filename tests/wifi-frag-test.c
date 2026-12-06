#include <assert.h>
#include <string.h>
#include "wifi_frag.h"
int main(void){
    uint8_t src[600]={8,1},a[600],b[600],c[600],out[600];
    src[4]=2;src[10]=4;src[16]=6;src[22]=0x50;src[23]=3;
    for(unsigned i=24;i<sizeof src;i++)src[i]=(uint8_t)i;
    assert(wifi_frag_count(src,sizeof src,200)==3);
    size_t na=wifi_frag_make(src,sizeof src,200,0,a,sizeof a);
    size_t nb=wifi_frag_make(src,sizeof src,200,1,b,sizeof b);
    size_t nc=wifi_frag_make(src,sizeof src,200,2,c,sizeof c);
    assert(na==224&&nb==224&&nc==200&&!(c[1]&4));
    wifi_frag_rx r={0};
    assert(!wifi_frag_feed(&r,a,na,1,1,0,out,sizeof out)&&r.active);
    assert(!wifi_frag_feed(&r,b,nb,2,1,10,out,sizeof out)&&r.active);
    assert(wifi_frag_feed(&r,c,nc,3,1,20,out,sizeof out)==sizeof src&&!memcmp(out,src,sizeof src)&&!r.active);
    assert(!wifi_frag_feed(&r,a,na,4,1,30,out,sizeof out));
    assert(!wifi_frag_feed(&r,c,nc,5,1,40,out,sizeof out)&&!r.active);
    assert(!wifi_frag_feed(&r,a,na,6,1,50,out,sizeof out));
    assert(!wifi_frag_feed(&r,b,nb,7,2,60,out,sizeof out)&&!r.active);
    assert(!wifi_frag_feed(&r,a,na,8,2,70,out,sizeof out));
    assert(!wifi_frag_feed(&r,b,nb,10,2,80,out,sizeof out)&&!r.active);
    assert(!wifi_frag_feed(&r,a,na,11,2,90,out,sizeof out));
    assert(!wifi_frag_feed(&r,b,nb,12,2,1090,out,sizeof out)&&!r.active);
    return 0;
}
