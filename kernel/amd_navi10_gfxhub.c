#include "amd_navi10_gfxhub.h"
/* Register identifiers and fields: AMD GFX10.1 gc_10_1_0_offset.h,
 * gc_10_1_0_sh_mask.h, navi10_ip_offset.h; gfxhub_v2_0.c.
 * GC segment 0 is at dword offset 0x1260. */
enum { GC=0x1260, CTL=GC+0x1620, REQ=GC+0x1643, ACK=GC+0x1655,
 RANGE=GC+0x1667, ROOT=GC+0x168b, START=GC+0x16ab, END=GC+0x16cb };
#define LIMIT (1ULL<<48)
static int valid(amd_navi10_gfxhub *g){
 return g&&!g->fault&&g->owned_idle&&g->publish_tables&&g->delay_us&&g->engine<18&&
 (!!g->read==!!g->write)&&(g->read||(g->bar5&&g->bytes>=(END+2u)*4u));
}
static uint32_t rd(amd_navi10_gfxhub *g,unsigned r){return g->read?g->read(g->cookie,r):g->bar5[r];}
static void wr(amd_navi10_gfxhub *g,unsigned r,uint32_t v){if(g->write)g->write(g->cookie,r,v);else g->bar5[r]=v;}
static int fault(amd_navi10_gfxhub *g){g->fault=1;g->ready=0;return -1;}
static int put(amd_navi10_gfxhub *g,unsigned r,uint32_t v){
 wr(g,r,v);return rd(g,r)==v;
}
static int pair(amd_navi10_gfxhub *g,unsigned r,uint64_t v){
 return put(g,r,(uint32_t)v)&&put(g,r+1,(uint32_t)(v>>32));
}
int amd_navi10_gfxhub_flush(void *p){
 amd_navi10_gfxhub *g=p;
 if(!valid(g)||!g->ready||g->owned_idle(g->cookie)!=1)return 0;
 if(g->publish_tables(g->cookie)!=1)return fault(g);
 __sync_synchronize();
 wr(g,REQ+g->engine,0x00f80001u);
 (void)rd(g,REQ+g->engine);
 for(unsigned i=0;i<50000;i++){
  uint32_t ack=rd(g,ACK+g->engine);
  if(ack==UINT32_MAX)break;
  if(ack&1u)return 1;
  g->delay_us(g->cookie,1);
 }
 return fault(g);
}
int amd_navi10_gfxhub_init(amd_navi10_gfxhub *g,uint64_t root,uint64_t root_bytes,uint64_t va,uint64_t span){
 if(!valid(g)||g->ready||!root||(root&4095)||root>=LIMIT||!root_bytes||
 (root_bytes&4095)||root_bytes>LIMIT-root||!span||(va&4095)||(span&4095)||
 va>=LIMIT||span>LIMIT-va||span/4096>root_bytes/8||g->owned_idle(g->cookie)!=1)return 0;
 uint32_t ctrl=rd(g,CTL);
 if(ctrl==UINT32_MAX||(ctrl&1u))return 0;
 if(g->publish_tables(g->cookie)!=1)return fault(g);
 __sync_synchronize();
 /* Flat VMID0 root takes a byte address; aperture registers take page indices. */
 if(!pair(g,ROOT,root)||!pair(g,START,va>>12)||!pair(g,END,(va+span-1)>>12)||
 !put(g,RANGE+2*g->engine,UINT32_MAX)||!put(g,RANGE+2*g->engine+1,0x1fu)||
 !put(g,CTL,(ctrl&~0x87u)|1u))return fault(g);
 g->ready=1;
 if(amd_navi10_gfxhub_flush(g)!=1)return fault(g);
 return 1;
}
