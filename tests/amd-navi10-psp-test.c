#include <assert.h>
#include "amd_navi10_psp.h"
static uint32_t ring[1024],cmd[256],fence,wptr;
static unsigned timeout,denied,seen,delay_count;
static int ready(void *x){(void)x;return 1;}
static int sync(void *x,int dir){(void)x;if(dir&&!timeout){
 unsigned i=(wptr+1008)&1023;
 assert(ring[i+2]==1024&&cmd[0]==1024&&cmd[1]==1&&cmd[2]==6&&cmd[10]==2);
 fence=ring[i+5];cmd[216]=denied;cmd[218]=0x900000;seen++;
 }return 1;}
static void delay(void *x,unsigned n){(void)x;assert(n==10);delay_count++;}
int main(void){
 amd_navi10_psp p={.ring=ring,.cmd=cmd,.fence=&fence,.wptr=&wptr,.ring_va=0x100000,.cmd_va=0x200000,.fence_va=0x300000,.ready=ready,.sync=sync,.delay_us=delay};
 amd_navi10_psp_image im={0x400000,4096,2};uint64_t loaded;
 im.address=p.cmd_va;assert(!amd_navi10_psp_load(&p,&im,&loaded)&&!wptr&&!seen);
 im.address=0x400000;assert(amd_navi10_psp_load(&p,&im,&loaded)==1&&loaded==0x900000&&wptr==16&&seen==1);
 denied=1;assert(amd_navi10_psp_load(&p,&im,&loaded)==-1&&p.fault&&!loaded);
 assert(!amd_navi10_psp_load(&p,&im,&loaded)&&seen==2);
 p.fault=0;denied=0;timeout=1;assert(amd_navi10_psp_load(&p,&im,&loaded)==-1&&delay_count==50000&&p.fault);
 return 0;
}
