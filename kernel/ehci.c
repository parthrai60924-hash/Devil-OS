#include "ehci.h"
#include "pci.h"
#include "mmio.h"
#include "memory.h"
#include "timer.h"
#include "serial.h"
static volatile uint32_t *op;
static volatile uint32_t *caps;
static const pci_device_t *controller;
static unsigned ports;
int ehci_probe(void){
    if(op)return 1;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *d=pci_device_get(i);
        if(d->class_code!=12||d->subclass!=3||d->interface!=0x20||!(pci_read_command(d)&2))continue;
        uint64_t bar=pci_mmio_bar0(d);
        volatile uint32_t *cap=bar?mmio_map_boot_window(bar,4096):0;
        if(!cap)continue;
        uint32_t c=cap[0];unsigned offset=c&255,n=cap[1]&15;
        if(c==UINT32_MAX||offset<0x10||(offset&3)||!n||offset+0x44+4*n>4096)continue;
        op=cap+offset/4;caps=cap;controller=d;ports=n;return 1;
    }
    return 0;
}
unsigned ehci_port_count(void){return ports;}
int ehci_port_connected(unsigned p){return op&&p<ports&&(op[0x44/4+p]&1);}

/* Opt-in direct high-speed EP0 GET_DESCRIPTOR smoke test.
 * No companion controller, hub, bulk or periodic transfer support yet. */
static int wait_reg(volatile uint32_t *reg,uint32_t mask,uint32_t value,unsigned ticks){
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<10000000;i++){
        if((*reg&mask)==value)return 1;
        if(timer_monotonic_ticks()-start>=ticks)break;
        __asm__ volatile("pause");
    }
    return 0;
}
static int delay_ticks(unsigned ticks){
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<30000000;i++){
        if(timer_monotonic_ticks()-start>=ticks)return 1;
        __asm__ volatile("pause");
    }
    return 0;
}
static void barrier(void){__asm__ volatile("mfence":::"memory");}
static int released(void){
    unsigned pos=(caps[2]>>8)&255;
    for(unsigned i=0;pos>=0x40&&pos<=0xfc&&!(pos&3)&&i<48;i++){
        uint32_t v=pci_config_read32(controller,pos);
        if((v&255)==1&&(v&(1u<<16)))return 0;
        unsigned next=(v>>8)&255;
        if(!next)return 1;
        if(next==pos)return 0;
        pos=next;
    }
    return pos==0;
}
static void qtd(volatile uint32_t *t,uint32_t next,uint32_t alt,uint32_t buf,unsigned bytes,unsigned pid,unsigned toggle){
    for(unsigned i=0;i<16;i++)t[i]=0;
    t[0]=next;t[1]=alt;t[2]=(toggle<<31)|(bytes<<16)|(3u<<10)|(pid<<8)|0x80u;
    t[3]=buf;
}
int ehci_descriptor_test(void){
    if(!ehci_probe()||!released()||!memory_get_hhdm_offset()){serial_print("USB: EHCI ownership or mapping unavailable.\r\n");return 0;}
    uint16_t old=pci_read_command(controller);
    pci_write_command(controller,(old|2u|0x400u)&~4u);
    op[0]=0;
    if(!wait_reg(op+1,1u<<12,1u<<12,100))goto fail;
    op[0]=2;
    if(!wait_reg(op,2,0,100))goto fail;
    op[2]=0;op[1]=0x3f;
    uint64_t physical=pmm_alloc_page();
    if(!physical||physical>UINT32_MAX-4095u)goto fail;
    uint32_t p=(uint32_t)physical;
    volatile uint32_t *page=(volatile uint32_t *)(memory_get_hhdm_offset()+physical);
    for(unsigned i=0;i<1024;i++)page[i]=0;
    volatile uint32_t *qh=page,*setup=page+64,*data=page+80,*status=page+96;
    volatile uint8_t *request=(volatile uint8_t *)(page+128);
    volatile uint8_t *reply=(volatile uint8_t *)(page+144);
    /* QH, three qTDs and buffers, all contained in one DMA page. */
    qh[0]=p|2;qh[1]=(2u<<12)|(1u<<14)|(1u<<15)|(64u<<16);
    qh[2]=1u<<30;qh[4]=1;qh[5]=1;
    op[4]=0;op[6]=p;
    pci_write_command(controller,old|2u|4u|0x400u);
    op[0]=1u|(8u<<16);op[0x40/4]=1;
    if(!wait_reg(op+1,1u<<12,0,100))goto stop;
    int found=0;
    for(unsigned i=0;i<ports;i++){
        volatile uint32_t *port=op+0x44/4+i;
        if(caps[1]&(1u<<4))*port=(*port&~0x2au)|(1u<<12);
        if(!delay_ticks(2))goto stop;
        if(!(*port&1))continue;
        *port=(*port&~(0x2au|4u))|(1u<<8);
        if(!delay_ticks(6))goto stop;
        *port=*port&~(0x2au|(1u<<8));
        if(!wait_reg(port,1u<<8,0,100))continue;
        if(!delay_ticks(2))goto stop;
        if((*port&5)==5){found=1;break;}
    }
    if(!found){serial_print("USB: EHCI no enabled high-speed port.\r\n");goto stop;}
    serial_print("USB: EHCI port reset completed.\r\n");
    request[0]=0x80;request[1]=6;request[2]=0;request[3]=1;
    request[4]=request[5]=0;request[6]=18;request[7]=0;
    qtd(setup,p+320,1,p+512,8,2,0);
    qtd(data,p+384,p+384,p+576,18,1,1);
    qtd(status,1,1,0,0,0,1);
    qh[4]=p+256;qh[5]=1;qh[6]=0;
    barrier();op[0]|=1u<<5;
    int ok=wait_reg(status+2,0x80,0,200)&&!(status[2]&0x7cu)&&
           !(setup[2]&0xfcu)&&!(data[2]&0xfcu)&&
           ((data[2]>>16)&0x7fff)==0&&reply[0]==18&&reply[1]==1&&reply[7]==64;
    op[0]&=~(1u<<5);
    if(!wait_reg(op+1,1u<<15,0,100))goto stop;
    op[0]=0;
    if(!wait_reg(op+1,1u<<12,1u<<12,100))goto fail;
    pci_write_command(controller,old&~4u);
    pmm_free_page(physical);
    serial_print(ok?"USB: EHCI high-speed device descriptor received.\r\n":"USB: EHCI descriptor transaction incomplete.\r\n");
    return ok;
stop:
    serial_print("USB: EHCI transfer stopped before completion.\r\n");
    op[0]=0;
    if(wait_reg(op+1,1u<<12,1u<<12,100))pmm_free_page(physical);
fail:
    pci_write_command(controller,old&~4u);
    return 0;
}
