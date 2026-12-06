#include "wifi_amsdu.h"
static const uint8_t snap[6]={0xaa,0xaa,3,0,0,0};
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,unsigned n){while(n--)if(*a++!=*b++)return 0;return 1;}
static int addresses(const uint8_t *p){
    /* Reject the known ambiguous RFC1042 destination encoding. */
    unsigned any=0;for(unsigned i=6;i<12;i++)any|=p[i];
    return any&&!(p[6]&1)&&!eq(p,snap,6);
}
size_t wifi_amsdu_pack(const wifi_amsdu_frame *frames,unsigned count,uint8_t *out,size_t cap){
    if(!frames||!out||!count||count>16)return 0;
    size_t total=0;
    for(unsigned i=0;i<count;i++){
        const uint8_t *p=frames[i].frame;size_t n=frames[i].len;
        if(!p||n<14||n>1514||p[12]<6||!addresses(p)||(p[12]==0x88&&p[13]==0x8e))return 0;
        size_t step=n+8;if(i+1<count)step=(step+3)&~(size_t)3;
        if(step>3839-total||step>cap-total)return 0;
        total+=step;
    }
    size_t pos=0;
    for(unsigned i=0;i<count;i++){
        const uint8_t *p=frames[i].frame;size_t n=frames[i].len,body=n-6;
        cp(out+pos,p,12);out[pos+12]=(uint8_t)(body>>8);out[pos+13]=(uint8_t)body;
        cp(out+pos+14,snap,6);cp(out+pos+20,p+12,n-12);pos+=n+8;
        if(i+1<count)while(pos&3)out[pos++]=0;
    }
    return pos;
}
int wifi_amsdu_validate(const uint8_t *in,size_t n,unsigned *count){
    if(!in||!count||n<22||n>3839)return 0;
    size_t p=0;unsigned c=0;
    while(p<n){
        if(n-p<22||++c>16||!addresses(in+p))return 0;
        unsigned body=((unsigned)in[p+12]<<8)|in[p+13];
        if(body<8||body>1508||body>n-p-14||!eq(in+p+14,snap,6)||in[p+20]<6||
           (in[p+20]==0x88&&in[p+21]==0x8e))return 0;
        p+=14+body;if(p==n){*count=c;return 1;}
        p=(p+3)&~(size_t)3;
        if(p>=n)return 0;
    }
    return 0;
}
size_t wifi_amsdu_unpack(const uint8_t *in,size_t n,unsigned index,uint8_t *out,size_t cap){
    unsigned count;
    if(!out||!wifi_amsdu_validate(in,n,&count)||index>=count)return 0;
    size_t p=0;
    for(unsigned i=0;i<index;i++)p=(p+14+((unsigned)in[p+12]<<8)+in[p+13]+3)&~(size_t)3;
    unsigned body=((unsigned)in[p+12]<<8)|in[p+13];
    if(cap<body+6)return 0;
    cp(out,in+p,12);cp(out+12,in+p+20,body-6);return body+6;
}
