#include "amd_navi10_display.h"
/* AMD DCN 2.0 register definitions: Linux dcn_2_0_0_offset.h,
 * dcn_2_0_0_sh_mask.h and navi10_ip_offset.h.
 * Timing sequence follows optc1_disable_crtc / optc2_enable_crtc.
 * Only an exclusive display owner may invoke these callbacks. */
#define DCN_BASE 0x34c0u
#define MASTER 1u
#define CURRENT 0x10000u
#define DISABLE_POINT 0x300u
#define VTG_ENABLE 0x80000000u
#define OTG_BUSY 0x10000u
#define POLLS 1000000u
static unsigned otg(unsigned p){return DCN_BASE+0x1b41u+0x80u*p;}
static unsigned clockreg(unsigned p){return DCN_BASE+0x1b86u+0x80u*p;}
static unsigned vtg(unsigned p){return DCN_BASE+0x528u+p;}
static int valid(const amd_navi10_display *d){
 return d&&d->regs&&d->pipe<6&&d->bytes>=4ull*(clockreg(d->pipe)+1);
}
static void update(volatile uint32_t *r,uint32_t mask,uint32_t value){
 uint32_t old=*r;*r=(old&~mask)|(value&mask);(void)*r;
}
static int wait_bits(volatile uint32_t *r,uint32_t mask,uint32_t expect){
 for(unsigned i=0;i<POLLS;i++){
  uint32_t v=*r;if(v==UINT32_MAX)return 0;
  if((v&mask)==expect)return 1;
  __asm__ volatile("pause");
 }
 return 0;
}
int amd_navi10_display_suspend(void *context){
 amd_navi10_display *d=context;
 if(!valid(d)||d->saved)return 0;
 volatile uint32_t *o=d->regs+otg(d->pipe),*v=d->regs+vtg(d->pipe);
 uint32_t a=*o,b=*v;
 if(a==UINT32_MAX||b==UINT32_MAX||
    ((a&MASTER)!=0)!=((a&CURRENT)!=0))return 0;
 d->saved_otg=a;d->saved_vtg=b;d->saved=1;
 if(a&MASTER){
  update(o,MASTER|DISABLE_POINT,DISABLE_POINT);
  update(v,VTG_ENABLE,0);
 }
 return wait_bits(o,CURRENT,0)&&
        wait_bits(d->regs+clockreg(d->pipe),OTG_BUSY,0);
}
int amd_navi10_display_resume(void *context){
 amd_navi10_display *d=context;
 if(!valid(d))return 0;
 if(!d->saved)return 1;
 volatile uint32_t *o=d->regs+otg(d->pipe),*v=d->regs+vtg(d->pipe);
 if(*o==UINT32_MAX||*v==UINT32_MAX)return 0;
 update(v,VTG_ENABLE,d->saved_vtg);
 update(o,MASTER|DISABLE_POINT,d->saved_otg);
 if(!wait_bits(o,CURRENT,(d->saved_otg&MASTER)?CURRENT:0))return 0;
 d->saved=0;return 1;
}

int amd_navi10_group_resume(void *context){
 amd_navi10_display_group *g=context;
 if(!g||(g->pending&~63u))return 0;
 for(unsigned i=6;i>0;i--){
  unsigned bit=1u<<(i-1);
  if((g->pending&bit)&&amd_navi10_display_resume(&g->pipes[i-1]))
   g->pending&=~bit;
 }
 return !g->pending;
}
int amd_navi10_group_suspend(void *context){
 amd_navi10_display_group *g=context;
 if(!g||!g->mask||(g->mask&~63u)||g->pending)return 0;
 for(unsigned i=0;i<6;i++){
  if(!(g->mask&(1u<<i)))continue;
  amd_navi10_display *d=&g->pipes[i];
  if(!valid(d)||d->pipe!=i||d->saved)return 0;
 }
 for(unsigned i=0;i<6;i++){
  unsigned bit=1u<<i;
  if(!(g->mask&bit))continue;
  int ok=amd_navi10_display_suspend(&g->pipes[i]);
  if(g->pipes[i].saved)g->pending|=bit;
  if(!ok){amd_navi10_group_resume(g);return 0;}
 }
 return 1;
}
