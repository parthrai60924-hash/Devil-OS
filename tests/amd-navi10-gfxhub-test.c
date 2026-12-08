#include "amd_navi10_gfxhub.h"
#include <assert.h>
static uint32_t regs[0x3000];
static unsigned writes,timeout;
static int owned(void *p){(void)p;return 1;}
static int sync(void *p){(void)p;return 1;}
static void delay(void *p,unsigned n){(void)p;(void)n;}
static uint32_t readreg(void *p,unsigned r){(void)p;assert(r<0x3000);return regs[r];}
static void writereg(void *p,unsigned r,uint32_t v){
 (void)p;assert(r<0x3000);writes++;regs[r]=v;
 if(r==0x1260+0x1643+2)regs[0x1260+0x1655+2]=timeout?0:1;
}
int main(void){
 amd_navi10_gfxhub g={.owned_idle=owned,.publish_tables=sync,.delay_us=delay,.engine=2,.read=readreg,.write=writereg};
 assert(!amd_navi10_gfxhub_init(&g,0x100000,4096,0x200000,0x400000)&&!writes);
 regs[0x1260+0x1620]=1;
 assert(!amd_navi10_gfxhub_init(&g,0x100000,4096,0x200000,0x200000)&&!writes);
 regs[0x1260+0x1620]=0;
 assert(amd_navi10_gfxhub_init(&g,0x100000,4096,0x200000,0x200000)==1&&g.ready);
 assert(regs[0x1260+0x168b]==0x100000&&regs[0x1260+0x16ab]==0x200&&regs[0x1260+0x16cb]==0x3ff);
 timeout=1;assert(amd_navi10_gfxhub_flush(&g)==-1&&g.fault&&!g.ready);
 assert(!amd_navi10_gfxhub_flush(&g));
 return 0;
}
