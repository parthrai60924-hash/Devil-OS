#include "pci.h"
#include "mmio.h"
#include "serial.h"

enum { PCI_INVENTORY_CAPACITY = 256 };
static pci_device_t devices[PCI_INVENTORY_CAPACITY];
static unsigned count;
static unsigned omitted;

/* PCI configuration mechanism 1, on PCI segment zero. The scan only reads
 * device registers, and runs before any PCI function driver takes ownership. */
static uint32_t pci_read(unsigned bus, unsigned slot, unsigned function, unsigned reg)
{
    uint32_t address = 0x80000000u | bus << 16 | slot << 11 | function << 8 | reg;
    uint32_t value;
    __asm__ volatile ("outl %0, %w1" : : "a"(address), "Nd"(0xcf8));
    __asm__ volatile ("inl %w1, %0" : "=a"(value) : "Nd"(0xcfc));
    return value;
}

uint32_t pci_config_read32(const pci_device_t *device,unsigned offset)
{
    if (!device || offset > 252 || (offset & 3)) return UINT32_MAX;
    return pci_read(device->bus,device->slot,device->function,offset);
}

uint16_t pci_io_bar(const pci_device_t *device,unsigned index)
{
    if (!device || index > 5 || device->header_type != 0)
        return 0;
    uint32_t raw = pci_read(device->bus, device->slot, device->function, 0x10 + 4 * index);
    if (!(raw & 1) || (raw & 0xffff0000u))
        return 0;
    return (uint16_t)(raw & ~3u);
}

uint16_t pci_io_bar0(const pci_device_t *device) { return pci_io_bar(device,0); }

uint64_t pci_mmio_bar(const pci_device_t *device, unsigned index)
{
    if (index > 5 || device->header_type != 0)
        return 0;
    unsigned reg = 0x10 + index * 4;
    uint32_t low = pci_read(device->bus, device->slot, device->function, reg);
    unsigned type = (low >> 1) & 3;
    if ((low & 1) || (type != 0 && type != 2) || (type == 2 && index == 5))
        return 0;

    uint64_t address = low & ~15u;
    if (type == 2) {
        uint64_t high = pci_read(device->bus, device->slot, device->function, reg + 4);
        address |= high << 32;
    }
    return address;
}

uint64_t pci_mmio_bar0(const pci_device_t *device)
{
    return pci_mmio_bar(device, 0);
}

uint16_t pci_read_command(const pci_device_t *device)
{
    return pci_read(device->bus, device->slot, device->function, 4);
}

void pci_write_command(const pci_device_t *device, uint16_t command)
{
    uint32_t address = 0x80000004u | (uint32_t)device->bus << 16 |
                       (uint32_t)device->slot << 11 | (uint32_t)device->function << 8;
    __asm__ volatile ("outl %0, %w1" : : "a"(address), "Nd"(0xcf8));
    __asm__ volatile ("outw %0, %w1" : : "a"(command), "Nd"(0xcfc));
}

unsigned pci_device_count(void)
{
    return count;
}

unsigned pci_omitted_count(void)
{
    return omitted;
}

const pci_device_t *pci_device_get(unsigned index)
{
    return index < count ? &devices[index] : 0;
}

static const char *pci_class_name(const pci_device_t *device)
{
    switch (device->class_code) {
        case 0x01:
            switch (device->subclass) {
                case 0x00: return "SCSI CONTROLLER";
                case 0x01: return "IDE CONTROLLER";
                case 0x04: return "RAID CONTROLLER";
                case 0x06: return "SATA CONTROLLER";
                case 0x07: return "SAS CONTROLLER";
                case 0x08:
                    return device->interface == 0x02
                        ? "NVME CONTROLLER" : "NON-VOLATILE STORAGE";
                default: return "STORAGE CONTROLLER";
            }
        case 0x02:
            return device->subclass == 0 ? "ETHERNET CONTROLLER" : "NETWORK CONTROLLER";
        case 0x03: return "DISPLAY CONTROLLER";
        case 0x04: return "MULTIMEDIA CONTROLLER";
        case 0x05: return "MEMORY CONTROLLER";
        case 0x06:
            switch (device->subclass) {
                case 0: return "HOST BRIDGE";
                case 1: return "ISA BRIDGE";
                case 4: return "PCI-TO-PCI BRIDGE";
                default: return "BRIDGE";
            }
        case 0x07: return "COMMUNICATION CONTROLLER";
        case 0x08: return "SYSTEM PERIPHERAL";
        case 0x09: return "INPUT CONTROLLER";
        case 0x0c:
            if (device->subclass == 0x03)
                return "USB CONTROLLER";
            if (device->subclass == 0x05)
                return "SMBUS CONTROLLER";
            return "SERIAL BUS CONTROLLER";
        case 0x0d: return "WIRELESS CONTROLLER";
        default: return "OTHER CLASS";
    }
}

static void write_hex(char **output, unsigned value, unsigned digits)
{
    static const char hex[] = "0123456789ABCDEF";
    while (digits)
        *(*output)++ = hex[(value >> (--digits * 4)) & 15];
}

void pci_format_device(const pci_device_t *device, char out[PCI_DESCRIPTION_SIZE])
{
    char *p = out;
    write_hex(&p, device->bus, 2);
    *p++ = ':';
    write_hex(&p, device->slot, 2);
    *p++ = '.';
    write_hex(&p, device->function, 1);
    *p++ = ' ';
    write_hex(&p, device->vendor_id, 4);
    *p++ = ':';
    write_hex(&p, device->device_id, 4);
    *p++ = ' ';
    write_hex(&p, device->class_code, 2);
    write_hex(&p, device->subclass, 2);
    write_hex(&p, device->interface, 2);
    *p++ = ' ';
    const char *name = pci_class_name(device);
    while (*name && p < out + PCI_DESCRIPTION_SIZE - 1)
        *p++ = *name++;
    *p = '\0';
}

void pci_probe(void)
{
    count = 0;
    omitted = 0;
    for (unsigned bus = 0; bus < 256; bus++) {
        for (unsigned slot = 0; slot < 32; slot++) {
            uint32_t first_id = pci_read(bus, slot, 0, 0);
            if ((uint16_t)first_id == 0xffffu)
                continue;

            uint32_t first_header = pci_read(bus, slot, 0, 12);
            unsigned functions = first_header & (1u << 23) ? 8 : 1;
            for (unsigned fn = 0; fn < functions; fn++) {
                uint32_t id = fn ? pci_read(bus, slot, fn, 0) : first_id;
                if ((uint16_t)id == 0xffffu)
                    continue;

                if (count == PCI_INVENTORY_CAPACITY) {
                    omitted++;
                    continue;
                }
                uint32_t type = pci_read(bus, slot, fn, 8);
                uint32_t header = fn ? pci_read(bus, slot, fn, 12) : first_header;
                pci_device_t *device = &devices[count++];
                device->bus = bus;
                device->slot = slot;
                device->function = fn;
                device->vendor_id = id & 0xffffu;
                device->device_id = id >> 16;
                device->class_code = type >> 24;
                device->subclass = type >> 16;
                device->interface = type >> 8;
                device->revision = type;
                device->header_type = (header >> 16) & 0x7fu;

                char line[PCI_DESCRIPTION_SIZE];
                pci_format_device(device, line);
                serial_print("PCI: ");
                serial_print(line);
                serial_print("\r\n");
            }
        }
    }

    if (!count)
        serial_print("PCI: No devices found.\r\n");
    else if (omitted)
        serial_print("PCI: Inventory full; additional functions omitted.\r\n");
}

/* Boot-only, inactive endpoint resource sizing. Never disturb a live
 * display controller or a bus-mastering function. Caller owns PCI config. */
uint64_t pci_inactive_mem_bar32_size(const pci_device_t *d,unsigned index){
    if(!d||d->header_type!=0||index>5||(pci_read_command(d)&7u))return 0;
    for(unsigned i=0;i<index;i++){
        uint32_t v=pci_config_read32(d,0x10+4*i);
        if(v==UINT32_MAX)return 0;
        if((v&7u)==4u){if(i+1==index)return 0;i++;}
    }
    unsigned off=0x10+4*index;
    uint32_t old=pci_config_read32(d,off);
    if(old==UINT32_MAX||(old&7u)||!(old&~15u))return 0;
    uint32_t address=0x80000000u|((uint32_t)d->bus<<16)|
        ((uint32_t)d->slot<<11)|((uint32_t)d->function<<8)|off;
    __asm__ volatile("outl %0, %w1"::"a"(address),"Nd"(0xcf8));
    __asm__ volatile("outl %0, %w1"::"a"(UINT32_MAX),"Nd"(0xcfc));
    uint32_t mask=pci_config_read32(d,off)&~15u;
    __asm__ volatile("outl %0, %w1"::"a"(address),"Nd"(0xcf8));
    __asm__ volatile("outl %0, %w1"::"a"(old),"Nd"(0xcfc));
    if(pci_config_read32(d,off)!=old||!mask)return 0;
    uint32_t size=~mask+1u;
    if(!size||(size&(size-1u))||((old&~15u)&(size-1u)))return 0;
    return size;
}

/* Read-only PCI Enhanced Allocation lookup for a 32-bit memory BAR.
 * Reject malformed lists, disabled entries and unsupported 64-bit layouts.
 * Unlike BAR sizing, this does not alter a running device. */
uint64_t pci_active_ea_bar32_size(const pci_device_t *d,unsigned index){
    if(!d||d->header_type!=0||index>5)return 0;
    if(!(pci_config_read32(d,4)&(1u<<20)))return 0;
    unsigned cap=pci_config_read32(d,0x34)&255u;
    uint64_t result=0;
    for(unsigned steps=0;cap&&steps<48;steps++){
        if(cap<0x40||cap>0xfc||(cap&3))return 0;
        uint32_t head=pci_config_read32(d,cap);
        if(head==UINT32_MAX)return 0;
        if((head&255u)==0x14u){
            unsigned n=(head>>16)&63u,pos=cap+4;
            for(unsigned k=0;k<n;k++){
                if(pos>0xf4)return 0;
                uint32_t ent=pci_config_read32(d,pos);
                unsigned words=(ent&7u)+1;
                if(words<3||words>(256-pos)/4)return 0;
                if((ent>>31)&&((ent>>4)&15u)==index&&((ent>>8)&255u)==0){
                    uint32_t base=pci_config_read32(d,pos+4);
                    uint32_t max=pci_config_read32(d,pos+8);
                    uint32_t bar=pci_config_read32(d,0x10+4*index);
                    if(words!=3||(base&2u)||(max&2u)||(bar&15u)||
                       (base&~3u)!=(bar&~15u)||!(bar&~15u)||result)return 0;
                    result=(uint64_t)(max|3u)+1;
                    if(result>UINT64_C(0x100000000)-(bar&~15u))return 0;
                }
                pos+=words*4;
            }
            return result;
        }
        cap=(head>>8)&255u;
    }
    return 0;
}

/* Segment zero ECAM windows from a checksummed ACPI MCFG table. */
static uint64_t ecam_base[256];
void pci_register_ecam(uint64_t base,unsigned first,unsigned last){
    if(!base||(base&0xfffffu)||first>last||last>255||
       base>UINT64_MAX-((uint64_t)(last+1)<<20))return;
    for(unsigned b=first;b<=last;b++){
        uint64_t addr=base+((uint64_t)b<<20);
        if(ecam_base[b]&&ecam_base[b]!=addr)return;
    }
    for(unsigned b=first;b<=last;b++)ecam_base[b]=base+((uint64_t)b<<20);
}
uint64_t pci_active_rebar32_size(const pci_device_t *d,unsigned index){
    if(!d||d->header_type!=0||index>5||!ecam_base[d->bus]||
       d->slot>31||d->function>7)return 0;
    uint32_t bar=pci_config_read32(d,0x10+4*index);
    if(!bar||bar==UINT32_MAX||(bar&15u))return 0;
    for(unsigned i=0;i<index;i++){
        uint32_t v=pci_config_read32(d,0x10+4*i);
        if(v==UINT32_MAX)return 0;
        if((v&7u)==4u){if(i+1==index)return 0;i++;}
    }
    volatile uint32_t *cfg=mmio_map_boot_window(ecam_base[d->bus]+
        ((uint64_t)d->slot<<15)+((uint64_t)d->function<<12),4096);
    if(!cfg||cfg[0]!=((uint32_t)d->device_id<<16|d->vendor_id)||
       cfg[(0x10+4*index)/4]!=bar)return 0;
    unsigned pos=0x100;
    for(unsigned steps=0;steps<960;steps++){
        if(pos<0x100||pos>0xffc||(pos&3u))return 0;
        uint32_t hdr=cfg[pos/4];
        if(!hdr||hdr==UINT32_MAX)return 0;
        if((hdr&0xffffu)==0x15u){
            if(pos>0xff4)return 0;
            unsigned count=(cfg[(pos+8)/4]>>5)&7u;
            if(!count||count>6||pos+4+8*count>4096)return 0;
            unsigned seen=0;uint64_t result=0;
            for(unsigned i=0;i<count;i++){
                uint32_t cap=cfg[(pos+4+8*i)/4],ctrl=cfg[(pos+8+8*i)/4];
                unsigned idx=ctrl&7u,sz=(ctrl>>8)&31u;
                if(idx>5||(seen&(1u<<idx)))return 0;
                seen|=1u<<idx;
                if(idx!=index)continue;
                if(sz>12||!(cap&(1u<<(sz+4))))return 0;
                uint64_t size=UINT64_C(1)<<(20+sz);
                if((bar&~15u)%size||size>UINT64_C(0x100000000)-(bar&~15u))return 0;
                result=size;
            }
            return result;
        }
        unsigned next=hdr>>20;
        if(next<=pos)return 0;
        pos=next;
    }
    return 0;
}
