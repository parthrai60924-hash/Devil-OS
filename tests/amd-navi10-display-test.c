#include "amd_navi10_display.h"
#include <assert.h>
static uint32_t regs[0x6000];
int main(void){
 amd_navi10_display d={.regs=regs,.bytes=sizeof regs,.pipe=0};
 assert(amd_navi10_display_suspend(&d)&&d.saved);
 assert(amd_navi10_display_resume(&d)&&!d.saved);
 d.pipe=6;assert(!amd_navi10_display_suspend(&d));
 d.pipe=0;d.bytes=4;assert(!amd_navi10_display_suspend(&d));
 d.bytes=sizeof regs;regs[0x34c0+0x1b41]=0xffffffff;
 assert(!amd_navi10_display_suspend(&d)&&!d.saved);
 return 0;
}
