/* Experimental AR9285 PCIe hardware identity diagnostic.
 * Limited wake diagnostic only; no DMA enablement, RF calibration, TX or RX.
 * Use firmware-assigned BARs and temporarily enable memory decoding.
 * References: ath9k PCI EEPROM transaction and AR9002 register definitions. */
#include "ar9285.h"
#include "ar9285_reset.h"
#include "ar9285_init.h"
#include "pci.h"
#include "mmio.h"
#include "timer.h"
#include "serial.h"
static ar9285_info info;
static const char *status="AR9285 PROBE NOT REQUESTED";
static int good;
static const pci_device_t *probed_device;
const char *ar9285_status(void){return status;}
const ar9285_info *ar9285_get_info(void){return good?&info:0;}
/* Wake from network sleep only, never attempt a cold reset. Restore
 * the force-wake register after the diagnostic. */
static int wake_for_probe(volatile uint32_t *r,uint32_t *saved){
    unsigned state=r[0x7044/4]&15;
    *saved=r[0x704c/4];
    if(*saved==UINT32_MAX)return 0;
    if(state==2)return 1;
    if(state!=4&&state!=8)return 0;
    r[0x704c/4]=*saved|1u;
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<100000;i++){
        if((r[0x7044/4]&15)==2)return 1;
        if(timer_monotonic_ticks()-start>=10)break;
        __asm__ volatile("pause");
    }
    r[0x704c/4]=*saved;return 0;
}
static int read_word(void *ctx,unsigned offset,uint16_t *out){
    volatile uint32_t *r=ctx;
    if(offset>=256||!out)return 0;
    uint32_t before=r[0x407c/4];
    if(before==UINT32_MAX||(before&0x10000))return 0;
    (void)r[0x2000/4+offset];
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<100000;i++){
        uint32_t v=r[0x407c/4];
        if(v==UINT32_MAX||(v&0xc0000))return 0;
        if(!(v&0x30000)){*out=(uint16_t)v;return 1;}
        if(timer_monotonic_ticks()-start>=10)return 0;
        __asm__ volatile("pause");
    }
    return 0;
}
/* Serialized early-boot access only. Do not claim a bus-mastering device,
 * relocate BARs, or enable DMA during diagnostics. Restore PCI command
 * state on every exit; the active driver must own its own configuration. */
static volatile uint32_t *pci_prepare(const pci_device_t *d,uint16_t *saved){
    if(!d||d->header_type!=0||pci_config_read32(d,0)!=0x002b168cu)return 0;
    uint16_t cmd=pci_read_command(d);
    if(cmd==UINT16_MAX||(cmd&4))return 0;
    uint64_t bar=pci_mmio_bar0(d);
    if(!bar||(bar&4095)||bar>UINT64_MAX-0x8000)return 0;
    volatile uint32_t *r=mmio_map_boot_window(bar,0x8000);
    if(!r)return 0;
    *saved=cmd;
    if(!(cmd&2))pci_write_command(d,cmd|2u);
    if(pci_read_command(d)!=(uint16_t)(cmd|2u)){
        pci_write_command(d,cmd);
        return 0;
    }
    return r;
}
static int pci_restore(const pci_device_t *d,uint16_t saved){
    if(pci_read_command(d)!=saved)pci_write_command(d,saved);
    return pci_read_command(d)==saved;
}
int ar9285_probe(void){
    if(good)return 1;
    status="AR9285 NOT PRESENT";
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(!d||d->vendor_id!=0x168c||d->device_id!=0x002b||d->class_code!=2||d->subclass!=0x80)continue;
        status="AR9285 PRESENT BUT FIRMWARE STATE UNSUPPORTED";
        uint16_t cmd;
        volatile uint32_t *r=pci_prepare(d,&cmd);
        if(!r)break;
        if(!ar9285_revision(r[0x4020/4],&info.revision)){(void)pci_restore(d,cmd);break;}
        uint32_t wake;
        if(!wake_for_probe(r,&wake)){status="AR9285 WAKE OR FIRMWARE STATE UNSUPPORTED";(void)pci_restore(d,cmd);break;}
        status="AR9285 EEPROM READ OR VALIDATION FAILED";
        /* Mapping is volatile; read_word explicitly restores qualifier. */
        int valid=ar9285_eeprom_read_info(read_word,(void *)r,&info);
        r[0x704c/4]=wake;
        if(!pci_restore(d,cmd)){status="AR9285 PCI RESTORE FAILED";break;}
        if(!valid)break;
        probed_device=d;good=1;status="AR9285 EEPROM VALIDATED - RADIO TX/RX NOT READY";break;
    }
    serial_print("WIFI: ");serial_print(status);serial_print("\r\n");return good;
}

static uint32_t reset_read(void *ctx,unsigned reg){return ((volatile uint32_t *)ctx)[reg/4];}
static void reset_write(void *ctx,unsigned reg,uint32_t value){((volatile uint32_t *)ctx)[reg/4]=value;}
/* 100 Hz timer: wait two ticks for any sub-10ms hardware settling delay.
 * Bounded spin fails closed if interrupts or the timer are unavailable. */
static int reset_delay(void *ctx,unsigned us){
    (void)ctx;
    uint64_t start=timer_monotonic_ticks();
    uint64_t ticks=(uint64_t)us/10000+2;
    for(unsigned i=0;i<20000000;i++){
        if(timer_monotonic_ticks()-start>=ticks)return 1;
        __asm__ volatile("pause");
    }
    return 0;
}
int ar9285_reset(unsigned mode){
    if(mode<1||mode>3)return 0;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(!d||d->vendor_id!=0x168c||d->device_id!=0x002b||d->class_code!=2||d->subclass!=0x80)continue;
        uint16_t cmd;
        volatile uint32_t *r=pci_prepare(d,&cmd);
        if(!r)break;
        unsigned revision;
        if(!ar9285_revision(r[0x4020/4],&revision)){(void)pci_restore(d,cmd);break;}
        /* Reject active TX/RX and host interface timeouts; no recovery of
         * an already active device is attempted by this entry point. */
        uint32_t tx=r[0x0840/4],cr=r[0x0008/4];
        if(tx!=0||cr==UINT32_MAX||(cr&4)){(void)pci_restore(d,cmd);break;}
        good=0;
        ar9285_reset_io io={(void *)r,reset_read,reset_write,reset_delay};
        int ok=ar9285_reset_sequence(&io,mode);
        if(!pci_restore(d,cmd)){status="AR9285 PCI RESTORE FAILED";return 0;}
        status=ok?"AR9285 RESET COMPLETE - RF/DMA NOT READY":"AR9285 RESET FAILED";
        return ok;
    }
    status="AR9285 RESET PRECONDITIONS FAILED";return 0;
}

/* Early boot staging only: no DMA engine or RF activation until trusted
 * platform policy, DMA translation and board verification are ready. */
static ar9285_engine boot_engine;
static ar9285_transport boot_radio;
static ar9285_dma_memory boot_memory;
int ar9285_boot_prepare(void){
    if(boot_memory.transport)return 1;
    if(!ar9285_probe())return 0;
    boot_radio.engine=&boot_engine;
    if(!ar9285_dma_memory_allocate(&boot_memory,&boot_radio,4091)){
        status="AR9285 BOOT DMA ALLOCATION FAILED - RADIO OFF";
        serial_print("WIFI: ");serial_print(status);serial_print("\r\n");
        return 0;
    }
    status="AR9285 BOOT PCI/MMIO VALIDATED, DMA MEMORY RESERVED - RADIO OFF";
    serial_print("WIFI: ");serial_print(status);serial_print("\r\n");
    return 1;
}

/* Platform must explicitly attest a coherent identity DMA path and exclusive
 * ownership of a firmware-reserved BAR aperture of at least 64 KiB.
 * Never infer these conditions from the device ID or boot arguments. */
static volatile uint32_t *activation_regs;
static const pci_device_t *activation_device;
static unsigned activation_fault;
static uint32_t activation_read(void *ctx,unsigned reg){
    (void)ctx;
    if(!activation_regs||(reg&3)||reg>=0x10000)return UINT32_MAX;
    return activation_regs[reg/4];
}
static void activation_write(void *ctx,unsigned reg,uint32_t value){
    (void)ctx;
    if(activation_regs&&!(reg&3)&&reg<0x10000)activation_regs[reg/4]=value;
}
static int activation_master(void *ctx,int enable){
    (void)ctx;
    if(!activation_device||pci_config_read32(activation_device,0)!=0x002b168cu)return 0;
    uint16_t old=pci_read_command(activation_device);
    if(old==UINT16_MAX||!(old&2u))return 0;
    uint16_t next=enable?(old|4u):(old&~4u);
    pci_write_command(activation_device,next);
    return pci_read_command(activation_device)==next;
}
/* Optional trusted platform implementation; absence means no activation. */
__attribute__((weak)) int ar9285_platform_boot_config(ar9285_init_config *c,
    ar9285_transport *t,uint64_t bar){
    (void)c;(void)t;(void)bar;return 0;
}
static wifi_transport boot_output;
const wifi_transport *ar9285_boot_transport(void){
    return boot_radio.active&&!activation_fault?&boot_output:0;
}
int ar9285_boot_activate(void){
    if(activation_fault)return 0;
    if(boot_radio.active)return 1;
    if(!ar9285_boot_prepare()||!probed_device)return 0;
    const pci_device_t *d=probed_device;
    uint64_t bar=pci_mmio_bar0(d);
    ar9285_init_config c={0};
    c.transport=&boot_radio;
    if(!bar||(bar&4095)||bar>UINT64_MAX-0x10000||
       !ar9285_platform_boot_config(&c,&boot_radio,bar)||
       c.transport!=&boot_radio||boot_radio.engine!=&boot_engine||
       !c.policy||!c.legacy||!c.board_setup||!c.verify){
        status="AR9285 BOOT WAITING FOR TRUSTED PLATFORM CONFIG";
        goto report;
    }
    if(pci_config_read32(d,0)!=0x002b168cu||pci_mmio_bar0(d)!=bar)goto report;
    uint16_t saved=pci_read_command(d);
    if(saved==UINT16_MAX||(saved&4u))goto report;
    activation_regs=mmio_map_boot_window(bar,0x10000);
    if(!activation_regs)goto report;
    activation_device=d;
    pci_write_command(d,saved|2u);
    if(pci_read_command(d)!=(uint16_t)(saved|2u))goto rollback;
    uint32_t wake;
    if(!wake_for_probe(activation_regs,&wake))goto rollback;
    boot_engine.io=(ar9285_reset_io){0,activation_read,activation_write,reset_delay};
    boot_engine.bus_master=activation_master;
    c.eeprom=read_word;c.eeprom_ctx=(void *)activation_regs;
    ar9285_init_result result;
    if(ar9285_initialize(&c,&result,&boot_output)){
        status="AR9285 BOOT RADIO INITIALIZED";
        serial_print("WIFI: ");serial_print(status);serial_print("\r\n");
        return 1;
    }
    if(boot_engine.state!=AR9285_DMA_OFF||!activation_master(0,0)){
        activation_fault=1;
        status="AR9285 BOOT DMA FAULT - MEMORY RETAINED";
        goto report;
    }
    activation_regs[0x704c/4]=wake;
rollback:
    if(!pci_restore(d,saved))activation_fault=1;
    activation_device=0;activation_regs=0;
    status="AR9285 BOOT ACTIVATION FAILED";
report:
    serial_print("WIFI: ");serial_print(status);serial_print("\r\n");
    return 0;
}
