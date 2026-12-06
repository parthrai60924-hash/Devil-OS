#include "ehci.h"
#include "pci.h"
#include "mmio.h"
static volatile const uint32_t *op;
static unsigned ports;
int ehci_probe(void){
    if(op)return 1;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(d->class_code!=12||d->subclass!=3||d->interface!=0x20||!(pci_read_command(d)&2))continue;
        uint64_t bar=pci_mmio_bar0(d);
        volatile const uint32_t *cap=bar?mmio_map_boot_window(bar,4096):0;
        if(!cap)continue;
        uint32_t c=cap[0];unsigned offset=c&255,n=cap[1]&15;
        if(c==UINT32_MAX||offset<0x10||(offset&3)||!n||offset+0x44+4*n>4096)continue;
        op=cap+offset/4;ports=n;return 1;
    }
    return 0;
}
unsigned ehci_port_count(void){return ports;}
int ehci_port_connected(unsigned p){return op&&p<ports&&(op[0x44/4+p]&1);}
