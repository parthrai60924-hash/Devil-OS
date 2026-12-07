#include "gpu_inventory.h"
#include "serial.h"

/* Read-only AMD resource discovery. Never size BARs by writing all ones,
 * enable bus mastering, or touch GPU registers before ASIC-specific binding. */
static void print_hex64(uint64_t value){
    static const char hex[]="0123456789abcdef";
    char s[19]; s[0]='0';s[1]='x';
    for(unsigned i=0;i<16;i++)s[i+2]=hex[(value>>(60-4*i))&15u];
    s[18]=0;serial_print(s);
}
static void amd_resources(const pci_device_t *d){
    serial_print("AMD PCI revision: ");print_hex64(d->revision);
    serial_print("\r\n");
    if(d->header_type!=0)return;
    for(unsigned i=0;i<6;i++){
        uint32_t raw=pci_config_read32(d,0x10+4*i);
        if(raw==UINT32_MAX)break;
        if(raw&1u)continue;
        unsigned type=(raw>>1)&3u;
        if(type!=0&&type!=2)continue;
        if(type==2&&i==5)break;
        uint64_t base=raw&~15u;
        if(type==2){
            uint32_t high=pci_config_read32(d,0x10+4*(i+1));
            base|=(uint64_t)high<<32;
        }
        if(base){
            char idx[2]={(char)('0'+i),0};
            serial_print("AMD memory BAR ");serial_print(idx);
            serial_print(": ");print_hex64(base);
            serial_print((raw&8u)?" prefetchable\r\n":" non-prefetchable\r\n");
        }
        if(type==2)i++;
    }
    serial_print("AMD GPU: resources discovered only; ASIC driver not bound\r\n");
}
void gpu_inventory_report(void){
    unsigned found=0;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);gpu_vendor v=gpu_classify(d);
        if(v==GPU_NONE)continue;
        char line[PCI_DESCRIPTION_SIZE];pci_format_device(d,line);
        serial_print("GPU inventory: ");serial_print(gpu_vendor_name(v));serial_print(" ");serial_print(line);
        serial_print(" (identity only; no hardware acceleration claim)\r\n");found++;
        if(v==GPU_AMD)amd_resources(d);
    }
    if(!found)serial_print("GPU inventory: no PCI display controller found.\r\n");
}
