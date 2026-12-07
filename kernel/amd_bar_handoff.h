#ifndef DEVIL_AMD_BAR_HANDOFF_H
#define DEVIL_AMD_BAR_HANDOFF_H
#include <stdint.h>
/* Trusted loader/operator command line only. Exact format:
 * amd-bar5=bb:ss.f:rrrrrrrr:llllllll (hexadecimal).
 * Returns zero on malformed or mismatching resource descriptors. */
static inline int amd_bar_hex(const char **p,unsigned n,uint32_t *out){
    uint32_t x=0;
    for(unsigned i=0;i<n;i++){
        unsigned char c=(unsigned char)**p;unsigned v;
        if(c>='0'&&c<='9')v=c-'0';
        else if(c>='a'&&c<='f')v=c-'a'+10;
        else if(c>='A'&&c<='F')v=c-'A'+10;
        else return 0;
        x=(x<<4)|v;(*p)++;
    }
    *out=x;return 1;
}
static inline uint64_t amd_bar5_handoff(const char *p,unsigned bus,unsigned slot,
                                       unsigned fn,uint32_t raw){
    static const char prefix[]="amd-bar5=";
    if(!p)return 0;
    for(unsigned i=0;prefix[i];i++)if(*p++!=prefix[i])return 0;
    uint32_t b,s,f,base,len;
    if(!amd_bar_hex(&p,2,&b)||*p++!=':'||
       !amd_bar_hex(&p,2,&s)||*p++!='.'||
       !amd_bar_hex(&p,1,&f)||*p++!=':'||
       !amd_bar_hex(&p,8,&base)||*p++!=':'||
       !amd_bar_hex(&p,8,&len)||*p)return 0;
    if(b!=bus||s!=slot||f!=fn||s>31||f>7||
       !base||raw!=base||len<4096||(len&(len-1u))||
       (base&(len-1u))||(uint64_t)base+len>UINT64_C(0x100000000))return 0;
    return len;
}
#endif
