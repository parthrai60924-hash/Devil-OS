/* Polling legacy RTL8139 (10ec:8139), 32-bit DMA only. */
#include "rtl8139.h"
#include "memory.h"
static uint16_t io;
static const pci_device_t *nic;
static uint16_t original_command;
static volatile uint8_t *rx, *tx;
static unsigned cursor, slot;
static uint8_t mac[6];
static uint8_t r8(unsigned o) { uint8_t v; __asm__ volatile("inb %w1,%0":"=a"(v):"Nd"((uint16_t)(io+o))); return v; }
static uint16_t r16(unsigned o) { uint16_t v; __asm__ volatile("inw %w1,%0":"=a"(v):"Nd"((uint16_t)(io+o))); return v; }
static uint32_t r32(unsigned o) { uint32_t v; __asm__ volatile("inl %w1,%0":"=a"(v):"Nd"((uint16_t)(io+o))); return v; }
static void w8(unsigned o,uint8_t v) { __asm__ volatile("outb %0,%w1"::"a"(v),"Nd"((uint16_t)(io+o)):"memory"); }
static void w16(unsigned o,uint16_t v) { __asm__ volatile("outw %0,%w1"::"a"(v),"Nd"((uint16_t)(io+o)):"memory"); }
static void w32(unsigned o,uint32_t v) { __asm__ volatile("outl %0,%w1"::"a"(v),"Nd"((uint16_t)(io+o)):"memory"); }
static void fence(void) { __asm__ volatile("mfence":::"memory"); }
static void stop(void) {
    w16(0x3c,0); w8(0x37,0);
    pci_write_command(nic,original_command & ~4u);
    io=0;
}
int rtl8139_init(const pci_device_t *d) {
    if (io || !d || d->vendor_id!=0x10ec || d->device_id!=0x8139) return 0;
    uint16_t port=pci_io_bar0(d);
    uint64_t hhdm=memory_get_hhdm_offset();
    if (!port || port>0xff00 || !hhdm) return 0;
    io=port; nic=d; original_command=pci_read_command(d);
    pci_write_command(d,(original_command|1u|0x400u)&~4u);
    w8(0x52,0); w8(0x37,0x10);
    unsigned wait=1000000;
    while ((r8(0x37)&0x10) && --wait) __asm__ volatile("pause");
    if (!wait || r8(0x37)==0xff) { stop(); return 0; }
    unsigned any=0;
    for (unsigned i=0;i<6;i++) { mac[i]=r8(i); any|=mac[i]; }
    if (!any || (mac[0]&1)) { stop(); return 0; }
    uint64_t phys=pmm_alloc_contiguous(5);
    if (!phys || phys>UINT32_MAX-5*4096u) {
        if (phys) for (unsigned i=0;i<5;i++) pmm_free_page(phys+4096u*i);
        stop(); return 0;
    }
    rx=(volatile uint8_t *)(hhdm+phys);
    tx=rx+3*4096u;
    for (unsigned i=0;i<5*4096u;i++) rx[i]=0;
    cursor=slot=0;
    w16(0x3c,0); w16(0x3e,0xffff);
    w32(0x30,(uint32_t)phys);
    for (unsigned i=0;i<4;i++) w32(0x20+4*i,(uint32_t)phys+3*4096u+2048u*i);
    w16(0x38,0xfff0);
    pci_write_command(d,original_command|1u|4u|0x400u);
    w8(0x37,0x0c);
    /* 8 KiB receive ring with linear spill padding, unicast and broadcast. */
    w32(0x44,(7u<<13)|(7u<<8)|(1u<<7)|(1u<<3)|(1u<<1));
    w32(0x40,(3u<<24)|(6u<<8));
    return 1;
}
const uint8_t *rtl8139_mac(void) { return io?mac:0; }
int rtl8139_send(const uint8_t *data,unsigned length) {
    if (!io || !data || length<14 || length>1518) return 0;
    unsigned reg=0x10+4*slot;
    if (!(r32(reg)&(1u<<13))) return 0;
    unsigned size=length<60?60:length;
    for (unsigned i=0;i<size;i++) tx[slot*2048u+i]=i<length?data[i]:0;
    fence(); w32(reg,size|(8u<<16));
    slot=(slot+1)%4;
    return 1;
}
unsigned rtl8139_receive(uint8_t *data,unsigned capacity) {
    if (!io || !data) return 0;
    uint16_t flags=r16(0x3e);
    if (flags&0x0050u) { stop(); return 0; } /* overflow: fail closed */
    if (r8(0x37)&1u) return 0;
    fence();
    unsigned status=rx[cursor]|(unsigned)rx[cursor+1]<<8;
    unsigned size=rx[cursor+2]|(unsigned)rx[cursor+3]<<8;
    if (size==0xfff0) return 0; /* DMA not finished */
    if (size<4 || size>1522) { stop(); return 0; }
    unsigned length=size-4;
    unsigned result=0;
    if ((status&1u) && !(status&0x3eu) && length>=14 && length<=capacity) {
        for (unsigned i=0;i<length;i++) data[i]=rx[cursor+4+i];
        result=length;
    }
    cursor=((cursor+4+size+3)&~3u)%8192u;
    fence(); w16(0x38,(uint16_t)(cursor-16u));
    w16(0x3e,flags&0x000fu);
    return result;
}
