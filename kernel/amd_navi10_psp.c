#include "amd_navi10_psp.h"
#define LIMIT (1ULL<<48)
static int range(uint64_t a,uint64_t n){return a&&n&&a<LIMIT&&n<=LIMIT-a;}
static int separate(uint64_t a,uint64_t n,uint64_t b,uint64_t m){return a+n<=b||b+m<=a;}
/* GPCOM v1: command union offset 28, response offset 864, frame 64 bytes.
 * Linux psp_gfx_if.h. Caller has exclusive, quiescent kernel ring ownership. */
static int valid(amd_navi10_psp *p,uint64_t addr,uint32_t bytes){
 return p&&!p->fault&&p->ring&&p->cmd&&p->fence&&p->wptr&&
 p->ready&&p->sync&&p->delay_us&&p->cursor<1024&&!(p->cursor&15)&&
 p->sequence!=UINT32_MAX&&range(p->ring_va,4096)&&range(p->cmd_va,4096)&&
 range(p->fence_va,4)&&range(addr,bytes)&&
 !(p->ring_va&4095)&&!(p->cmd_va&4095)&&!(p->fence_va&3)&&!(addr&4095)&&
 !((uintptr_t)p->ring&3)&&!((uintptr_t)p->cmd&3)&&!((uintptr_t)p->fence&3)&&!((uintptr_t)p->wptr&3)&&
 separate(p->ring_va,4096,p->cmd_va,4096)&&separate(p->ring_va,4096,p->fence_va,4)&&
 separate(p->cmd_va,4096,p->fence_va,4)&&separate(addr,bytes,p->ring_va,4096)&&
 separate(addr,bytes,p->cmd_va,4096)&&separate(addr,bytes,p->fence_va,4)&&
 p->ready(p->ctx)==1&&*p->wptr==p->cursor;
}
static int submit(amd_navi10_psp *p,unsigned op,uint64_t addr,uint32_t bytes,uint32_t kind){
 for(unsigned i=0;i<256;i++)p->cmd[i]=0;
 p->cmd[0]=1024;p->cmd[1]=1;p->cmd[2]=op;
 p->cmd[7]=(uint32_t)addr;p->cmd[8]=(uint32_t)(addr>>32);
 p->cmd[9]=bytes;p->cmd[10]=kind;p->cmd[216]=UINT32_MAX;
 volatile uint32_t *f=p->ring+p->cursor;
 for(unsigned i=0;i<16;i++)f[i]=0;
 f[0]=(uint32_t)p->cmd_va;f[1]=(uint32_t)(p->cmd_va>>32);f[2]=1024;
 f[3]=(uint32_t)p->fence_va;f[4]=(uint32_t)(p->fence_va>>32);
 f[5]=++p->sequence;*p->fence=0;
 __sync_synchronize();
 if(p->sync(p->ctx,0)!=1){p->fault=1;return -1;}
 p->cursor=(p->cursor+16)&1023;*p->wptr=p->cursor;
 for(unsigned i=0;i<50000;i++){
  if(p->sync(p->ctx,1)!=1)break;
  if(*p->fence==p->sequence){
   if(p->cmd[216]==0)return 1;
   break;
  }
  p->delay_us(p->ctx,10);
 }
 p->fault=1;return -1;
}
int amd_navi10_psp_setup_tmr(amd_navi10_psp *p,uint64_t addr,uint32_t bytes){
 /* Physical VRAM path, no SR-IOV or virtual/physical pair. */
 if(!bytes||(bytes&4095)||!valid(p,addr,bytes))return 0;
 return submit(p,5,addr,bytes,0);
}
int amd_navi10_psp_load(amd_navi10_psp *p,const amd_navi10_psp_image *im,uint64_t *loaded){
 if(loaded)*loaded=0;
 if(!im||!loaded||im->bytes>16u*1024u*1024u||(im->bytes&3)||
 im->type<1||im->type>3||!valid(p,im->address,im->bytes))return 0;
 int rc=submit(p,6,im->address,im->bytes,im->type);
 if(rc!=1)return rc;
 uint64_t a=(uint64_t)p->cmd[219]<<32|p->cmd[218];
 if(!range(a,im->bytes)){p->fault=1;return -1;}
 *loaded=a;return 1;
}
