#include "wifi_frag.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,unsigned n){while(n--)if(*a++!=*b++)return 0;return 1;}
static int header(const uint8_t *p,size_t n){
    return p&&n>24&&n<=1532&&p[0]==8&&((p[1]&3)==1||(p[1]&3)==2)&&
        !(p[1]&0xc0)&&!(p[4]&1)&&!(p[10]&1);
}
void wifi_frag_clear(wifi_frag_rx *s){
    if(s)for(size_t i=0;i<sizeof(*s);i++)((volatile uint8_t *)s)[i]=0;
}
unsigned wifi_frag_count(const uint8_t *p,size_t n,size_t limit){
    if(!header(p,n)||(p[1]&4)||(p[22]&15)||limit<128||limit>1508)return 0;
    unsigned count=(unsigned)((n-24+limit-1)/limit);
    return count<=16?count:0;
}
size_t wifi_frag_make(const uint8_t *p,size_t n,size_t limit,unsigned idx,uint8_t *out,size_t cap){
    unsigned count=wifi_frag_count(p,n,limit);
    if(!count||idx>=count||!out||out==p)return 0;
    size_t off=idx*limit,body=n-24-off;
    if(body>limit)body=limit;
    if(cap<24+body)return 0;
    cp(out,p,24);out[1]=(uint8_t)((out[1]&~4u)|(idx+1<count?4u:0));
    out[22]=(uint8_t)((out[22]&0xf0u)|idx);
    cp(out+24,p+24+off,body);return 24+body;
}
size_t wifi_frag_feed(wifi_frag_rx *s,const uint8_t *p,size_t n,uint64_t pn,uint64_t epoch,uint64_t now,uint8_t *out,size_t cap){
    if(!s)return 0;
    if(!header(p,n)||!pn||pn>UINT64_C(0xffffffffffff)||!epoch||!out)goto drop;
    unsigned idx=p[22]&15,more=p[1]&4;
    if(s->active&&(now<s->start_ms||now-s->start_ms>=1000||epoch!=s->epoch))wifi_frag_clear(s);
    if(!idx){
        wifi_frag_clear(s);
        if(!more){if(cap<n)return 0;cp(out,p,n);return n;}
        cp(s->frame,p,n);s->len=n;s->pn=pn;s->epoch=epoch;s->start_ms=now;s->next=1;s->active=1;
        return 0;
    }
    if(!s->active||idx!=s->next||pn!=s->pn+1||epoch!=s->epoch||
       (p[1]&3)!=(s->frame[1]&3)||!eq(p+4,s->frame+4,18)||
       (p[22]&0xf0)!=(s->frame[22]&0xf0)||p[23]!=s->frame[23]||
       n-24>sizeof(s->frame)-s->len||(idx==15&&more))goto drop;
    cp(s->frame+s->len,p+24,n-24);s->len+=n-24;s->pn=pn;s->next++;
    if(more)return 0;
    if(cap<s->len)goto drop;
    size_t len=s->len;s->frame[1]&=~4u;s->frame[22]&=0xf0u;
    cp(out,s->frame,len);wifi_frag_clear(s);return len;
drop:
    wifi_frag_clear(s);return 0;
}
