/* Experimental AR9285 PCIe hardware identity diagnostic.
 * No register writes, DMA, reset, RF calibration, TX or RX.
 * Only inspect firmware-enabled, awake controllers with bus mastering off.
 * References: ath9k PCI EEPROM transaction and AR9002 register definitions. */
#include "ar9285.h"
#include "pci.h"
#include "mmio.h"
#include "timer.h"
#include "serial.h"
static ar9285_info info;
static const char *status="AR9285 PROBE NOT REQUESTED";
static int good;
const char *ar9285_status(void){return status;}
const ar9285_info *ar9285_get_info(void){return good?&info:0;}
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
int ar9285_probe(void){
    if(good)return 1;
    status="AR9285 NOT PRESENT";
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(!d||d->vendor_id!=0x168c||d->device_id!=0x002b||d->class_code!=2||d->subclass!=0x80)continue;
        status="AR9285 PRESENT BUT FIRMWARE STATE UNSUPPORTED";
        uint16_t cmd=pci_read_command(d);
        if(!(cmd&2)||(cmd&4))break;
        uint64_t bar=pci_mmio_bar0(d);
        if(!bar||(bar&4095)||bar>UINT64_MAX-0x8000)break;
        volatile uint32_t *r=mmio_map_boot_window(bar,0x8000);
        if(!r)break;
        if(!ar9285_revision(r[0x4020/4],&info.revision))break;
        if((r[0x7044/4]&15)!=2){status="AR9285 ASLEEP - NO WAKE ATTEMPT";break;}
        status="AR9285 EEPROM READ OR VALIDATION FAILED";
        /* Mapping is volatile; read_word explicitly restores qualifier. */
        if(!ar9285_eeprom_read_info(read_word,(void *)r,&info))break;
        good=1;status="AR9285 EEPROM VALIDATED - RADIO TX/RX NOT READY";break;
    }
    serial_print("WIFI: ");serial_print(status);serial_print("\r\n");return good;
}
