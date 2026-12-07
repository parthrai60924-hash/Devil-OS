#include "intel_gen6_memory.h"
#include <assert.h>
static unsigned flushes;
static void invalidate(void *p){(void)p;flushes++;}
static void scatter_flush(void *p){++*(unsigned *)p;}
int main(void){
 { volatile uint32_t entries[4]={0}; unsigned flushes=0;
   intel_gen6_ggtt gg={entries,4,scatter_flush,&flushes};
   const uint64_t good[]={0x1000,0x100003000ULL}, bad[]={0x2000,0x3001};
   uint32_t expected;
   assert(intel_gen6_ggtt_map_pages(&gg,1,good,2));
   assert(flushes==1 && entries[0]==0 && entries[3]==0);
   assert(intel_gen6_pte(good[1],&expected) && entries[2]==expected);
   assert(!intel_gen6_ggtt_map_pages(&gg,1,bad,2));
   assert(entries[1]==0x1003 && entries[2]==expected && flushes==1);
   assert(!intel_gen6_ggtt_map_pages(&gg,3,good,2));
   assert(intel_gen6_ggtt_replace_scratch(&gg,1,2,0x4000));
   assert(entries[1]==0x4003 && entries[2]==0x4003 && flushes==2);
 }

 uint32_t p=0;assert(intel_gen6_pte(0x123456000ull,&p)&&p==0x23456013u);
 assert(!intel_gen6_pte(1,&p)&&!intel_gen6_pte(1ull<<36,&p));
 uint32_t table[4]={0};intel_gen6_ggtt g={table,4,invalidate,0};
 assert(intel_gen6_ggtt_map(&g,1,0x1000,2)&&table[1]==0x1003&&table[2]==0x2003&&flushes==1);
 assert(!intel_gen6_ggtt_map(&g,3,0x1000,2)&&flushes==1);
 assert(!intel_gen6_ggtt_map(&g,0,(1ull<<36)-4096,2));
 assert(intel_gen6_ggtt_replace_scratch(&g,1,2,0x3000)&&table[1]==0x3003&&table[2]==0x3003&&flushes==2);return 0;
}
