
#include "serial.h"
#include "amd_bar_handoff.h"
#include "gpu_quiesce.h"
#include "amd_navi10_fw_boot.h"
#include "amd_navi10_engine.h"
#include "amd_navi10_owner.h"
#include "amd_navi10_provider.h"
void amd_navi10_boot_probe(void){
    (void)amd_navi10_owner_install();
    (void)amd_navi10_provider_install();
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(!d||d->vendor_id!=0x1002||d->device_id!=0x731f||d->class_code!=3)continue;
        uint64_t flags;
        __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
        uint16_t cmd=pci_read_command(d);
        int active=(cmd&7u)!=0;
        uint64_t length=active?((cmd&2u)?pci_active_ea_bar32_size(d,5):0):pci_inactive_mem_bar32_size(d,5);
        if(active&&(cmd&2u)&&!length)length=pci_active_rebar32_size(d,5);
        if(active&&(cmd&2u)&&!length){
            const char *cmdline=boot_command_line.response?boot_command_line.response->cmdline:0;
            length=amd_bar5_handoff(cmdline,d->bus,d->slot,d->function,pci_config_read32(d,0x24));
        }
        if(active&&!length){
            int result=gpu_quiesce_bar_size(d,5,&length);
            if(result<0){
                if(flags&(1ull<<9))__asm__ volatile("sti":::"memory");
                serial_print("AMD Navi10: GPU restoration failed; further probing aborted\r\n");
                return;
            }
        }
        int ok=0;
        amd_navi10_info info={0};
        if(length){
            if(!active)pci_write_command(d,cmd|2u);
            ok=amd_navi10_probe(d,length,&info);
            if(!active)pci_write_command(d,cmd);
        }
        if(flags&(1ull<<9))__asm__ volatile("sti":::"memory");
        if(ok){
            int native=amd_navi10_engine_boot_activate(d,&info);
            if(native==1){serial_print("AMD Navi10: native engine fence verified and backend registered\r\n");continue;}
            if(native<0){serial_print("AMD Navi10: native engine initialization fault; resources retained\r\n");return;}
        }
        if(ok){
            int fw=amd_navi10_fw_boot(d,&info);
            if(fw<0){serial_print("AMD Navi10: firmware upload uncertain; owner recovery required\r\n");return;}
            if(fw==1)serial_print("AMD Navi10: CP firmware programmed; CP halted\r\n");
            else serial_print("AMD Navi10: firmware or trusted engine owner unavailable\r\n");
        }
        if(!length)serial_print("AMD Navi10: no verified BAR length; native probe skipped\r\n");
        else if(active)serial_print(ok?"AMD Navi10: active-device NBIO read passed; existing display retained\r\n":"AMD Navi10: active-device probe failed; existing display retained\r\n");
        else serial_print(ok?"AMD Navi10: NBIO probe passed; graphics engine inactive\r\n":"AMD Navi10: NBIO probe failed; framebuffer fallback\r\n");
    }
}
