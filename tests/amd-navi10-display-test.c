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
 regs[0x34c0+0x1b41]=0;
 amd_navi10_display_group g={.mask=3};
 g.pipes[0]=(amd_navi10_display){.regs=regs,.bytes=sizeof regs,.pipe=0};
 g.pipes[1]=(amd_navi10_display){.regs=regs,.bytes=sizeof regs,.pipe=1};
 assert(amd_navi10_group_suspend(&g)&&g.pending==3);
 assert(!amd_navi10_group_suspend(&g));
 assert(amd_navi10_group_resume(&g)&&!g.pending);
 regs[0x34c0+0x1b41+0x80]=UINT32_MAX;
 assert(!amd_navi10_group_suspend(&g)&&!g.pending&&!g.pipes[0].saved);
 regs[0x34c0+0x1b41+0x80]=0;
 g.pipes[1].pipe=0;
 assert(!amd_navi10_group_suspend(&g)&&!g.pending);
 return 0;
}
