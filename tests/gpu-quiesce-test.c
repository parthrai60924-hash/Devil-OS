#include "gpu_quiesce.h"
#include <assert.h>
static uint16_t cmd=7;
static unsigned phase, writes;
static int display(void *p){(void)p;assert(phase==0);phase=1;return 1;}
static int dma(void *p){(void)p;assert(phase==1);phase=2;return 1;}
static int idle(void *p){(void)p;assert(phase==2);phase=3;return 1;}
static int resume_dma(void *p){(void)p;assert(phase==3&&cmd==7);phase=4;return 1;}
static int resume_display(void *p){(void)p;assert(phase==4);phase=5;return 1;}
uint16_t pci_read_command(const pci_device_t *d){(void)d;return cmd;}
void pci_write_command(const pci_device_t *d,uint16_t v){(void)d;cmd=v;writes++;}
uint64_t pci_inactive_mem_bar32_size(const pci_device_t *d,unsigned i){(void)d;assert(i==5&&cmd==0&&phase==3);return 0x80000;}
int main(void){
 pci_device_t d={0},other={0};uint64_t n=1;
 assert(!gpu_quiesce_bar_size(&d,5,&n)&&!n&&!writes);
 gpu_quiesce_ops o={display,dma,idle,resume_dma,resume_display,0};
 assert(gpu_quiesce_bind(&d,&o));
 assert(!gpu_quiesce_bar_size(&other,5,&n)&&!writes);
 assert(gpu_quiesce_bar_size(&d,5,&n)==1&&n==0x80000&&phase==5&&writes==2);
 return 0;
}
