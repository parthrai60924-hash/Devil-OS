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

/* DCN 2.0 HUBP0, segment 2; Linux dcn_2_0_0_offset.h and
 * dcn_2_0_0_sh_mask.h. Only an owner-validated packed RGB plane. */
#define P_CONFIG (DCN_BASE+0x05e5u)
#define P_CONTROL (DCN_BASE+0x05f3u)
#define P_LOW (DCN_BASE+0x060au)
#define P_HIGH (DCN_BASE+0x060bu)
#define P_SURFACE (DCN_BASE+0x061au)
#define P_FLIP (DCN_BASE+0x061bu)
#define P_FIELDS 0x77fu
#define P_BLANK 1u
#define P_IDLE 2u
#define P_TTU 0x1000u
static int plane_valid(amd_navi10_plane *p){
 return p&&p->regs&&p->bytes>=4ull*(P_FLIP+1);
}
int amd_navi10_plane_snapshot(void *context){
 amd_navi10_plane *p=context;
 if(!plane_valid(p)||p->saved)return 0;
 volatile uint32_t *r=p->regs;
 uint32_t c=r[P_CONFIG],a=r[P_LOW],h=r[P_HIGH],b=r[P_CONTROL];
 /* Format 8 is ARGB8888; other modes intentionally refused. */
 if(c==UINT32_MAX||a==UINT32_MAX||h==UINT32_MAX||b==UINT32_MAX||
    (c&0x7fu)!=8u||(h&~0xffffu)||!(a|h)||
    r[P_SURFACE]!=0||r[P_FLIP]==UINT32_MAX||
    (r[P_FLIP]&0x73301u))return 0;
 p->config=c;p->address_low=a;p->address_high=h;p->control=b;p->saved=1;
 return 1;
}
int amd_navi10_plane_suspend(void *context){
 amd_navi10_plane *p=context;
 if(!plane_valid(p))return 0;
 if(!p->saved&&!amd_navi10_plane_snapshot(p))return 0;
 volatile uint32_t *r=p->regs;
 if(r[P_CONTROL]==UINT32_MAX)return 0;
 update(r+P_CONTROL,P_BLANK|P_TTU,P_BLANK|P_TTU);
 return wait_bits(r+P_CONTROL,P_IDLE,P_IDLE);
}
int amd_navi10_plane_resume(void *context){
 amd_navi10_plane *p=context;
 if(!plane_valid(p))return 0;
 if(!p->saved)return 1;
 volatile uint32_t *r=p->regs;
 if(r[P_CONTROL]==UINT32_MAX||r[P_CONFIG]==UINT32_MAX||
    r[P_HIGH]==UINT32_MAX||r[P_LOW]==UINT32_MAX||
    r[P_SURFACE]!=0||r[P_FLIP]==UINT32_MAX||(r[P_FLIP]&0x73301u))return 0;
 if((r[P_CONTROL]&(P_BLANK|P_IDLE))!=(P_BLANK|P_IDLE))return 0;
 update(r+P_CONFIG,P_FIELDS,p->config);
 update(r+P_HIGH,0xffffu,p->address_high);
 r[P_LOW]=p->address_low;(void)r[P_LOW];
 if((r[P_CONFIG]&P_FIELDS)!=(p->config&P_FIELDS)||
    (r[P_HIGH]&0xffffu)!=p->address_high||r[P_LOW]!=p->address_low)return 0;
 update(r+P_CONTROL,P_BLANK|P_TTU,p->control);
 if(!wait_bits(r+P_CONTROL,P_BLANK|P_TTU,p->control&(P_BLANK|P_TTU)))return 0;
 p->saved=0;return 1;
}
