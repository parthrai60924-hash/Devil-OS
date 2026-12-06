#include "smbus.h"
#include "pci.h"
static uint16_t base;
static int timed_out;
static uint8_t rd(unsigned reg){uint8_t v;__asm__ volatile("inb %w1,%0":"=a"(v):"Nd"((uint16_t)(base+reg)));return v;}
static void wr(unsigned reg,uint8_t v){__asm__ volatile("outb %0,%w1"::"a"(v),"Nd"((uint16_t)(base+reg)):"memory");}
int smbus_init(void){
    if(timed_out)return 0;
    if(base)return 1;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(d->class_code!=12||d->subclass!=5||d->vendor_id!=0x8086)continue;
        /* ICH9 and ICH10 SMBus host register layout. */
        if(d->device_id!=0x2930 && d->device_id!=0x3a30 && d->device_id!=0x3a60)continue;
        uint32_t host=pci_config_read32(d,0x40);
        if(!(host&1)||(host&6)||!(pci_read_command(d)&1))continue;
        uint16_t b=pci_io_bar(d,4);
        if(!b||b>0xffe0)continue;
        base=b;
        if(rd(0)!=0xff && !(rd(0)&0x40))return 1;
        base=0;
    }
    return 0;
}
static int read_data(uint8_t addr,uint8_t cmd,uint16_t *v,int word){
    if(!base||!v||addr<8||addr>0x77)return 0;
    unsigned i;
    for(i=0;i<100000;i++){if(!(rd(0)&0x41))break;__asm__ volatile("pause");}
    if(i==100000)return 0;
    wr(0,0x1e);wr(3,cmd);wr(4,(uint8_t)((addr<<1)|1));wr(2,word?0x4c:0x48);
    for(i=0;i<1000000;i++){
        uint8_t s=rd(0);
        if(s&0x1c){wr(0,s&0x1e);return 0;}
        if(!(s&1)&&(s&2)){*v=rd(5);if(word)*v|=(uint16_t)rd(6)<<8;wr(0,2);return 1;}
        __asm__ volatile("pause");
    }
    /* Do not retry a timed-out controller until reboot. */
    timed_out=1;base=0;return 0;
}

int smbus_read_byte(uint8_t addr,uint8_t cmd,uint8_t *v){uint16_t n;if(!v||!read_data(addr,cmd,&n,0))return 0;*v=(uint8_t)n;return 1;}
int smbus_read_word(uint8_t addr,uint8_t cmd,uint16_t *v){return read_data(addr,cmd,v,1);}
