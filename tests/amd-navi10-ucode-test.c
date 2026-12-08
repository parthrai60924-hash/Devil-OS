#include <assert.h>
#include <string.h>
#include "amd_navi10_ucode.h"
static uint32_t regs[0xf850];
typedef struct {unsigned writes,verified,synced,delays;int reject,timeout;} mock;
static void put(uint8_t *p,uint32_t x){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(8*i));}
static int auth(void *p){return !((mock*)p)->reject;}
static int verify(void *p,unsigned i,const uint8_t *b,size_t n){mock*m=p;assert(i==m->verified++&&b&&n==52);return 1;}
static int sync(void *p,unsigned i,const amd_navi10_ucode_image *im){mock*m=p;assert(i==m->synced++&&im->pinned_cpu[0]==0x78);return 1;}
static void delay(void *p,unsigned us){mock*m=p;assert(us==1);m->delays++;}
static uint32_t readreg(void *p,uint32_t r){(void)p;return regs[r];}
static void writereg(void *p,uint32_t r,uint32_t x){mock*m=p;m->writes++;regs[r]=x;
    if(r>=0xf843&&r<=0xf84b&&(r&3)==3&&!m->timeout)regs[r]|=2;
}
int main(void){
    uint8_t b[52]={0},mem[3][4096]={{0}};
    put(b,52);put(b+4,44);put(b+8,1);put(b+12,0x1000a);put(b+16,7);
    put(b+20,8);put(b+24,44);put(b+36,1);put(b+40,1);put(b+44,0x12345678);put(b+48,0x98765432);
    amd_navi10_ucode_image im[3];
    for(unsigned i=0;i<3;i++)im[i]=(amd_navi10_ucode_image){b,sizeof b,mem[i],4096,0x100000+4096*i};
    mock m={0};amd_navi10_ucode_io io={0,0,&m,auth,verify,sync,delay,readreg,writereg};
    assert(amd_navi10_load_ucode(&io,im)==1&&m.verified==3&&m.synced==3);
    for(unsigned i=0;i<3;i++){
        assert(!memcmp(mem[i],b+44,8));
        assert(regs[0xf840+4*i]==im[i].gpu_va&&regs[0xf814+2*i]==7&&regs[0xf815+2*i]==0x98765432);
    }
    assert((regs[0x21b6]&0x15000000)==0x15000000);
    m=(mock){.reject=1};assert(!amd_navi10_load_ucode(&io,im)&&!m.writes);
    m=(mock){0};put(b+40,3);assert(!amd_navi10_load_ucode(&io,im)&&!m.writes);put(b+40,1);
    m=(mock){0};im[1].gpu_va=im[0].gpu_va;assert(!amd_navi10_load_ucode(&io,im)&&!m.writes);im[1].gpu_va+=4096;
    memset(regs,0,sizeof regs);m=(mock){.timeout=1};
    assert(amd_navi10_load_ucode(&io,im)==-1&&m.delays==50000&&regs[0xf840]==0);
    return 0;
}
