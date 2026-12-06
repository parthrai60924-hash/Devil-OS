#include "random.h"
static void wipe(void *p,size_t n){volatile uint8_t *v=p;while(n--)*v++=0;}
int random_fill_words(void *out,size_t n,random_word_source source,void *ctx){
    if((!out&&n)||!source||n>4096)return 0;
    uint8_t *p=out;size_t remaining=n;
    while(remaining){
        uint64_t v=0;unsigned attempts=10;
        while(attempts&&!source(ctx,&v))--attempts;
        if(!attempts){wipe(&v,sizeof v);wipe(out,n);return 0;}
        unsigned take=remaining<8?(unsigned)remaining:8;
        for(unsigned i=0;i<take;i++)p[i]=(uint8_t)(v>>(8*i));
        wipe(&v,sizeof v);p+=take;remaining-=take;
    }
    return 1;
}
int random_hardware_available(void){
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0),"c"(0));
    if(a<1)return 0;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(1),"c"(0));
    return (c>>30)&1;
}
static int cpu_word(void *ctx,uint64_t *v){
    (void)ctx;unsigned char ok;uint64_t word;
    __asm__ volatile("rdrand %0; setc %1":"=r"(word),"=qm"(ok)::"cc");
    if(!ok)return 0;
    *v=word;wipe(&word,sizeof word);return 1;
}
int random_bytes(void *out,size_t n){
    if((!out&&n)||n>4096)return 0;
    if(!n)return 1;
    if(!random_hardware_available()){wipe(out,n);return 0;}
    return random_fill_words(out,n,cpu_word,0);
}
