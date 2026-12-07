
#include "serial.h"
void amd_navi10_boot_probe(void){
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(!d||d->vendor_id!=0x1002||d->device_id!=0x731f||d->class_code!=3)continue;
        uint64_t flags;
        __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
        uint16_t cmd=pci_read_command(d);
        uint64_t length=pci_inactive_mem_bar32_size(d,5);
        int ok=0;
        if(length){
            amd_navi10_info info;
            pci_write_command(d,cmd|2u);
            ok=amd_navi10_probe(d,length,&info);
            pci_write_command(d,cmd);
        }
        if(flags&(1ull<<9))__asm__ volatile("sti":::"memory");
        if(!length)serial_print("AMD Navi10: active or unvalidated BAR; native probe skipped\r\n");
        else serial_print(ok?"AMD Navi10: NBIO probe passed; graphics engine inactive\r\n":"AMD Navi10: NBIO probe failed; framebuffer fallback\r\n");
    }
}
