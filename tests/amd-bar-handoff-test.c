#include "amd_bar_handoff.h"
#include <assert.h>
int main(void){
 const char *s="amd-bar5=03:00.0:f0000000:00080000";
 assert(amd_bar5_handoff(s,3,0,0,0xf0000000)==0x80000);
 assert(!amd_bar5_handoff(s,4,0,0,0xf0000000));
 assert(!amd_bar5_handoff(s,3,0,0,0xf0000008));
 assert(!amd_bar5_handoff("amd-bar5=03:00.0:f0000000:00030000",3,0,0,0xf0000000));
 assert(!amd_bar5_handoff("amd-bar5=03:00.0:f0000000:00080000x",3,0,0,0xf0000000));
 assert(!amd_bar5_handoff("amd-bar5=",3,0,0,0xf0000000));
 assert(!amd_bar5_handoff(0,3,0,0,0xf0000000));
 return 0;
}
