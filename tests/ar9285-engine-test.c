#include <assert.h>
#include "ar9285_engine.h"
typedef struct {uint32_t regs[0x9000/4];int master,stuck,fail_master;unsigned writes;} fake;
static uint32_t rd(void *p,unsigned r){return ((fake *)p)->regs[r/4];}
static void wr(void *p,unsigned r,uint32_t v){
    fake *f=p;f->writes++;
    if(r==8){if(v==4&&f->master)f->regs[2]=4;if(v==32&&!f->stuck)f->regs[2]=0;}
    else f->regs[r/4]=v;
}
static int delay(void *p,unsigned us){(void)p;return us!=0;}
static int master(void *p,int enabled){fake *f=p;if(f->fail_master)return 0;f->master=enabled;return 1;}
int main(void){
    static fake f;f.regs[0x7044/4]=2;
    ar9285_engine e={.io={&f,rd,wr,delay},.bus_master=master};
    assert(!ar9285_dma_start(&e,0x100000000ull)&&!f.writes);
    assert(ar9285_dma_start(&e,0x1000));
    assert(e.state==AR9285_DMA_ACTIVE&&f.master&&f.regs[3]==0x1000);
    assert(f.regs[0x8048/4]&0x02000020);
    assert(!ar9285_dma_start(&e,0x2000));
    assert(ar9285_dma_stop(&e)&&!f.master&&e.state==AR9285_DMA_OFF);
    assert(ar9285_dma_start(&e,0x2000));f.stuck=1;
    assert(!ar9285_dma_stop(&e)&&!f.master&&e.state==AR9285_DMA_FAULT);
    assert(!ar9285_dma_start(&e,0x3000));f.stuck=0;
    assert(ar9285_dma_stop(&e));
    f.fail_master=1;assert(!ar9285_dma_start(&e,0x1000)&&e.state==AR9285_DMA_FAULT);
    return 0;
}
