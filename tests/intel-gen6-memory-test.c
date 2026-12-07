#include "intel_gen6_memory.h"
#include <assert.h>
static unsigned flushes;
static void invalidate(void *p){(void)p;flushes++;}
int main(void){
 uint32_t p=0;assert(intel_gen6_pte(0x123456000ull,&p)&&p==0x23456011u);
 assert(!intel_gen6_pte(1,&p)&&!intel_gen6_pte(1ull<<36,&p));
 uint32_t table[4]={0};intel_gen6_ggtt g={table,4,invalidate,0};
 assert(intel_gen6_ggtt_map(&g,1,0x1000,2)&&table[1]==0x1001&&table[2]==0x2001&&flushes==1);
 assert(!intel_gen6_ggtt_map(&g,3,0x1000,2)&&flushes==1);
 assert(!intel_gen6_ggtt_map(&g,0,(1ull<<36)-4096,2));
 assert(intel_gen6_ggtt_replace_scratch(&g,1,2,0x3000)&&table[1]==0x3001&&table[2]==0x3001&&flushes==2);return 0;
}
