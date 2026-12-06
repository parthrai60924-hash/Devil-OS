#include "gpu_inventory.h"
#include "serial.h"
void gpu_inventory_report(void){
    unsigned found=0;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);gpu_vendor v=gpu_classify(d);
        if(v==GPU_NONE)continue;
        char line[PCI_DESCRIPTION_SIZE];pci_format_device(d,line);
        serial_print("GPU inventory: ");serial_print(gpu_vendor_name(v));serial_print(" ");serial_print(line);
        serial_print(" (identity only; no hardware acceleration claim)\r\n");found++;
    }
    if(!found)serial_print("GPU inventory: no PCI display controller found.\r\n");
}
