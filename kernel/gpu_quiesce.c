#include "gpu_quiesce.h"
static const pci_device_t *owner;
static gpu_quiesce_ops ops;
static int busy;
int gpu_quiesce_bind(const pci_device_t *d,const gpu_quiesce_ops *o){
    if(busy||owner||!d||!o||!o->suspend_display||!o->suspend_dma||
       !o->idle||!o->resume_dma||!o->resume_display)return 0;
    owner=d;ops=*o;return 1;
}
/* Serialized BSP boot operation. Never attempt destructive sizing without
 * a bound device owner. Return -1 for restoration failure, 0 for refusal. */
int gpu_quiesce_bar_size(const pci_device_t *d,unsigned index,uint64_t *out){
    if(!out)return 0;
    *out=0;
    if(!owner||owner!=d||busy||index>5)return 0;
    busy=1;
    int display=1,dma=0,restored=1;
    uint64_t size=0;
    if(ops.suspend_display(ops.context)){
        dma=1;
        if(ops.suspend_dma(ops.context)&&ops.idle(ops.context)){
            uint16_t cmd=pci_read_command(d);
            if(cmd!=UINT16_MAX){
                pci_write_command(d,cmd&~7u);
                if(!(pci_read_command(d)&7u))size=pci_inactive_mem_bar32_size(d,index);
                pci_write_command(d,cmd);
                if(pci_read_command(d)!=cmd){busy=0;return -1;}
            }
        }
    }
    if(dma&&!ops.resume_dma(ops.context))restored=0;
    if(display&&!ops.resume_display(ops.context))restored=0;
    busy=0;
    if(!restored)return -1;
    *out=size;
    return size?1:0;
}
