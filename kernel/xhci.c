#include <stdint.h>

#include "memory.h"
#include "mmio.h"
#include "pci.h"
#include "serial.h"
#include "timer.h"
#include "xhci.h"
#include "usb_hid_boot.h"
#include "usb_desktop_input.h"

enum {
    MMIO_LENGTH = 65536,
    USB_COMMAND = 0, USB_STATUS = 4, PAGE_SIZES = 8,
    COMMAND_RING = 0x18, DCBAAP = 0x30, CONFIG = 0x38,
    PORT_BASE = 0x400, PORT_STRIDE = 16,
    RUN = 1, RESET = 2, HALTED = 1, NOT_READY = 1 << 11,
    DMA_COMMAND_RING = 0x100, DMA_EVENT_RING = 0x200, DMA_ERST = 0x400,
    RING_SIZE = 16
};

static volatile uint32_t *operational;
static unsigned ports;
static const char *status = "NO XHCI CONTROLLER";

static void write_address(volatile uint32_t *base, unsigned offset, uint64_t address)
{
    base[offset / 4] = (uint32_t)address;
    base[offset / 4 + 1] = address >> 32;
}

static int wait_bits(volatile uint32_t *reg, uint32_t mask, uint32_t expected)
{
    uint64_t first = timer_get_ticks();
    for (unsigned i = 0; i < 5000000; i++) {
        if ((*reg & mask) == expected)
            return 1;
        if (timer_get_ticks() - first >= 100)
            break;
        __asm__ volatile ("pause");
    }
    return 0;
}

static int firmware_released(volatile uint32_t *base)
{
    unsigned capability = (base[0x10 / 4] >> 16) * 4;
    while (capability) {
        if (capability >= MMIO_LENGTH)
            return 0;
        uint32_t header = base[capability / 4];
        if ((header & 255) == 1 && (header & (1u << 16)))
            return 0;
        unsigned next = ((header >> 8) & 255) * 4;
        if (!next)
            break;
        capability += next;
    }
    return 1;
}

static const pci_device_t *find_xhci(void)
{
    for (unsigned i = 0; i < pci_device_count(); i++) {
        const pci_device_t *device = pci_device_get(i);
        if (device->class_code == 0x0c && device->subclass == 3 && device->interface == 0x30)
            return device;
    }
    return 0;
}


/* Single directly attached USB2 boot HID device, polling only. DMA pages
 * remain reserved for controller lifetime. No hubs or SuperSpeed devices. */
typedef struct { volatile uint32_t *p; uint64_t phys; unsigned next,cycle; } trb_ring;
typedef struct { uint32_t a,b,c,d; } xevent;
static trb_ring commands,ep0,interrupt_in;
static volatile uint32_t *events,*erdp_base,*doorbells,*dcbaa;
static uint64_t event_phys;
static unsigned event_next,event_cycle,context_words,slot_id,root_port,speed,dci;
static volatile uint32_t *input_context;
static uint64_t input_phys,report_phys;
static volatile uint8_t *report_buf;
static unsigned report_protocol,report_size;
static uint64_t pending_trb;
static int hid_live,first_report;
static void fence(void){__asm__ volatile("mfence":::"memory");}
static void clear_words(volatile uint32_t *p,unsigned n){for(unsigned i=0;i<n;i++)p[i]=0;}
static int alloc_dma(uint64_t *phys,volatile uint32_t **virt){
    uint64_t h=memory_get_hhdm_offset();if(!h)return 0;
    *phys=pmm_alloc_page();if(!*phys)return 0;
    *virt=(volatile uint32_t *)(h+*phys);clear_words(*virt,1024);return 1;
}
static void ring_link(trb_ring *r){
    volatile uint32_t *t=r->p+15*4;
    t[0]=(uint32_t)r->phys;t[1]=r->phys>>32;t[2]=0;
    fence();t[3]=(6u<<10)|2u|r->cycle;
}
static uint64_t push_trb(trb_ring *r,uint64_t a,uint32_t b,uint32_t flags){
    unsigned i=r->next;volatile uint32_t *t=r->p+i*4;
    t[0]=(uint32_t)a;t[1]=a>>32;t[2]=b;
    fence();t[3]=flags|r->cycle;fence();
    if(++r->next==15){ring_link(r);r->next=0;r->cycle^=1;}
    return r->phys+16*i;
}
static int take_event(xevent *e){
    volatile uint32_t *t=events+event_next*4;
    if((t[3]&1)!=event_cycle)return 0;
    fence();e->a=t[0];e->b=t[1];e->c=t[2];e->d=t[3];
    if(++event_next==16){event_next=0;event_cycle^=1;}
    write_address(erdp_base,0x18,(event_phys+16*event_next)|8u);
    return 1;
}
static uint64_t event_pointer(const xevent *e){return ((uint64_t)e->b<<32)|(e->a&~15u);}
static int wait_event(unsigned type,uint64_t address,xevent *e){
    uint64_t start=timer_get_ticks();
    for(unsigned i=0;i<10000000;i++){
        if(take_event(e)){
            if(((e->d>>10)&63)==type&&event_pointer(e)==address)return 1;
        }
        if(timer_get_ticks()-start>=200)return 0;
        __asm__ volatile("pause");
    }
    return 0;
}
static int command(unsigned type,uint64_t parameter,unsigned slot,xevent *e){
    uint64_t trb=push_trb(&commands,parameter,0,(type<<10)|(slot<<24));
    doorbells[0]=0;
    return wait_event(33,trb,e)&&(e->c>>24)==1;
}
static volatile uint32_t *ictx(unsigned i){return input_context+i*context_words;}
static void make_ep(volatile uint32_t *c,trb_ring *r,unsigned type,unsigned packet,unsigned interval){
    c[0]=interval<<16;c[1]=(3u<<1)|(type<<3)|(packet<<16);
    c[2]=(uint32_t)r->phys|1;c[3]=r->phys>>32;
    c[4]=type==4?8u:(packet|(packet<<16));
}
static int new_ring(trb_ring *r){
    if(!alloc_dma(&r->phys,&r->p))return 0;
    r->next=0;r->cycle=1;ring_link(r);return 1;
}
/* All control requests are serialized; buffer offset zero is reused only
 * after status-stage completion. Short reads are accepted and bounded. */
static int control(uint8_t bm,uint8_t req,uint16_t value,uint16_t index,unsigned length,unsigned *actual){
    if(length>1024)return 0;
    if(actual)*actual=0;
    uint64_t setup=(uint64_t)bm|((uint64_t)req<<8)|((uint64_t)value<<16)|((uint64_t)index<<32)|((uint64_t)length<<48);
    unsigned in=(bm&0x80)!=0;
    push_trb(&ep0,setup,8,(2u<<10)|(1u<<6)|(length?((in?3u:2u)<<16):0));
    uint64_t data=0;
    if(length)data=push_trb(&ep0,report_phys,length,(3u<<10)|(in?1u<<16:0)|(1u<<2));
    uint64_t last=push_trb(&ep0,0,0,(4u<<10)|(1u<<5)|((!length||!in)?1u<<16:0));
    doorbells[slot_id]=1;
    unsigned received=length;
    uint64_t start=timer_get_ticks();
    for(unsigned i=0;i<10000000;i++){
        xevent e;
        if(take_event(&e)&&((e.d>>10)&63)==32&&(e.d>>24)==slot_id&&((e.d>>16)&31)==1){
            unsigned code=e.c>>24,remain=e.c&0xffffffu;
            uint64_t ptr=event_pointer(&e);
            if(ptr==data&&code==13&&remain<=length)received=length-remain;
            else if(ptr==last&&code==1){if(actual)*actual=received;return 1;}
            else return 0;
        }
        if(timer_get_ticks()-start>=200)return 0;
        __asm__ volatile("pause");
    }
    return 0;
}
static uint8_t cfg[1024];
static int reset_port(unsigned p){
    volatile uint32_t *reg=operational+(PORT_BASE+p*PORT_STRIDE)/4;
    uint32_t v=*reg;unsigned ps=(v>>10)&15;
    if(!(v&1)||ps<1||ps>3)return 0;
    *reg=(v&(1u<<9))|(1u<<4);
    if(!wait_bits(reg,(1u<<4)|(1u<<1),1u<<1))return 0;
    speed=(*reg>>10)&15;return speed>=1&&speed<=3;
}
static void arm_report(void){
    pending_trb=push_trb(&interrupt_in,report_phys,report_size,(1u<<10)|(1u<<5)|(1u<<2));
    doorbells[slot_id]=dci;
}
static int start_boot_hid(void){
    for(root_port=0;root_port<ports;root_port++)if(reset_port(root_port))break;
    if(root_port==ports)return 0;
    xevent e;
    if(!command(9,0,0,&e))return 0;
    slot_id=e.d>>24;if(slot_id!=1)return 0;
    uint64_t output_phys;volatile uint32_t *output,*report;
    if(!alloc_dma(&output_phys,&output)||!alloc_dma(&input_phys,&input_context)||
       !alloc_dma(&report_phys,&report)||!new_ring(&ep0)||!new_ring(&interrupt_in))return 0;
    report_buf=(volatile uint8_t *)report;
    write_address(dcbaa,slot_id*8,output_phys);
    unsigned packet=speed==3?64:8;
    ictx(0)[1]=3;
    ictx(1)[0]=(speed<<20)|(1u<<27);ictx(1)[1]=(root_port+1)<<16;
    make_ep(ictx(2),&ep0,4,packet,0);
    if(!command(11,input_phys,slot_id,&e))return 0;
    unsigned got;
    if(!control(0x80,6,0x100,0,8,&got)||got<8||report_buf[1]!=1)return 0;
    unsigned mps=report_buf[7];
    if(speed==1 && (mps==8||mps==16||mps==32||mps==64) && mps!=packet){
        clear_words(input_context,1024);ictx(0)[1]=2;
        /* Evaluate Context changes only EP0 Max Packet Size. */
        ictx(2)[1]=mps<<16;
        if(!command(13,input_phys,slot_id,&e))return 0;
    }else if(mps!=packet)return 0;
    if(!control(0x80,6,0x200,0,9,&got)||got<9||report_buf[1]!=2)return 0;
    unsigned total=report_buf[2]|(unsigned)report_buf[3]<<8;
    if(total<9||total>sizeof(cfg))return 0;
    if(!control(0x80,6,0x200,0,total,&got)||got!=total)return 0;
    for(unsigned i=0;i<total;i++)cfg[i]=report_buf[i];
    usb_hid_boot_endpoint ep;
    report_protocol=1;
    if(!usb_hid_boot_find(cfg,total,1,&ep)){
        report_protocol=2;if(!usb_hid_boot_find(cfg,total,2,&ep))return 0;
    }
    if(ep.max_packet> (speed==3?1024u: speed==2?8u:64u))return 0;
    if(!control(0,9,cfg[5],0,0,0))return 0;
    dci=(ep.endpoint&15)*2+1;
    unsigned interval=0;
    if(speed==3){if(ep.interval>16)return 0;interval=ep.interval-1;}
    else {unsigned x=ep.interval;while(x>1){x>>=1;interval++;}interval+=3;}
    clear_words(input_context,1024);
    ictx(0)[1]=1u|(1u<<dci);
    ictx(1)[0]=(speed<<20)|(dci<<27);ictx(1)[1]=(root_port+1)<<16;
    make_ep(ictx(dci+1),&interrupt_in,7,ep.max_packet,interval);
    if(!command(12,input_phys,slot_id,&e))return 0;
    if(!control(0x21,11,0,ep.interface_number,0,0))return 0; /* SET_PROTOCOL boot */
    report_size=report_protocol==1?8:ep.max_packet;
    hid_live=1;first_report=0;arm_report();
    serial_print(report_protocol==1?"USB: xHCI boot keyboard configured.\r\n":"USB: xHCI boot mouse configured.\r\n");
    return 1;
}
void xhci_poll(void){
    if(!hid_live)return;
    if(!xhci_port_connected(root_port)){hid_live=0;usb_desktop_disconnect();return;}
    xevent e;
    for(unsigned i=0;i<16&&take_event(&e);i++){
        if(((e.d>>10)&63)!=32||(e.d>>24)!=slot_id||((e.d>>16)&31)!=dci||event_pointer(&e)!=pending_trb)continue;
        unsigned code=e.c>>24,remain=e.c&0xffffffu;
        if((code!=1&&code!=13)||remain>report_size){hid_live=0;usb_desktop_disconnect();return;}
        unsigned n=report_size-remain;uint8_t bytes[1024];
        for(unsigned j=0;j<n;j++)bytes[j]=report_buf[j];
        int valid=report_protocol==1?usb_desktop_keyboard_report(bytes,n):usb_desktop_mouse_report(bytes,n);
        if(valid&&!(first_report&1)){first_report|=1;serial_print("USB: xHCI boot HID report received.\r\n");}
        if(valid&&report_protocol==1&&!(first_report&2)){
            unsigned pressed=0;for(unsigned j=2;j<n;j++)pressed|=bytes[j];
            if(pressed){first_report|=2;serial_print("USB: xHCI boot keyboard key report received.\r\n");}
        }
        if(valid&&report_protocol==2&&n>=3&&(bytes[1]||bytes[2])&&!(first_report&4)){
            first_report|=4;serial_print("USB: xHCI boot mouse movement report received.\r\n");
        }
        arm_report();
    }
}

static const char *start_controller(const pci_device_t *device, volatile uint32_t *base,
                                    int *ownership_taken)
{
    uint32_t cap = base[0];
    unsigned length = cap & 255;
    unsigned max_slots = base[1] & 255;
    unsigned max_ports = base[1] >> 24;
    unsigned doorbell = base[0x14 / 4] & ~3u;
    unsigned runtime = base[0x18 / 4] & ~31u;
    if (cap == UINT32_MAX || length < 0x20 || length % 4 || !max_slots ||
        !max_ports || doorbell < 0x20 || doorbell > MMIO_LENGTH - 8 ||
        runtime < 0x20 || runtime > MMIO_LENGTH - 0x40)
        return "XHCI CAPABILITIES UNAVAILABLE";

    if (!firmware_released(base))
        return "XHCI FIRMWARE STILL OWNS CONTROLLER";

    volatile uint32_t *op = base + length / 4;
    if (!wait_bits(&op[USB_STATUS / 4], NOT_READY, 0))
        return "XHCI CONTROLLER NOT READY";
    *ownership_taken = 1;
    op[USB_COMMAND / 4] &= ~RUN;
    if (!wait_bits(&op[USB_STATUS / 4], HALTED, HALTED))
        return "XHCI HALT TIMED OUT";
    op[USB_COMMAND / 4] = RESET;
    if (!wait_bits(&op[USB_COMMAND / 4], RESET, 0) ||
        !wait_bits(&op[USB_STATUS / 4], NOT_READY, 0))
        return "XHCI RESET TIMED OUT";
    serial_print("USB: xHCI controller reset completed.\r\n");

    if (!(op[PAGE_SIZES / 4] & 1) || (base[2] & 0xfbe00000u))
        return "XHCI PAGE SIZE OR SCRATCHPADS UNSUPPORTED";

    /* The existing physical allocator returns a 4 KiB aligned, low DMA page.
     * This page contains the DCBAA and the initial command and event rings. */
    uint64_t dma = pmm_alloc_page();
    if (!dma || !memory_get_hhdm_offset())
        return "XHCI DMA PAGE UNAVAILABLE";
    volatile uint32_t *page = (volatile uint32_t *)(memory_get_hhdm_offset() + dma);
    for (unsigned i = 0; i < 1024; i++)
        page[i] = 0;

    volatile uint32_t *cmd = page + DMA_COMMAND_RING / 4;
    volatile uint32_t *event = page + DMA_EVENT_RING / 4;
    volatile uint32_t *erst = page + DMA_ERST / 4;
    volatile uint32_t *interrupter = base + (runtime + 0x20) / 4;
    write_address(erst, 0, dma + DMA_EVENT_RING);
    erst[2] = RING_SIZE;
    interrupter[8 / 4] = 1;
    write_address(interrupter, 0x18, dma + DMA_EVENT_RING);
    write_address(interrupter, 0x10, dma + DMA_ERST);
    op[CONFIG / 4] = 1;
    write_address(op, DCBAAP, dma);
    write_address(op, COMMAND_RING, (dma + DMA_COMMAND_RING) | 1u);

    /* No Op Command TRB. A successful completion proves the controller
     * fetched the command through DMA and posted to the event ring. */
    commands=(trb_ring){cmd,dma+DMA_COMMAND_RING,1,1};
    ring_link(&commands);
    cmd[3] = (23u << 10) | 1u;
    fence();
    pci_write_command(device, pci_read_command(device) | 6u);
    op[USB_COMMAND / 4] = RUN;
    if (!wait_bits(&op[USB_STATUS / 4], HALTED, 0))
        goto failed;
    base[doorbell / 4] = 0;
    if (!wait_bits(&event[3], 1, 1) ||
        ((event[3] >> 10) & 63u) != 33 ||
        (event[2] >> 24) != 1 ||
        (((uint64_t)event[1] << 32) | (event[0] & ~15u)) != dma + DMA_COMMAND_RING)
        goto failed;

    write_address(interrupter, 0x18, (dma + DMA_EVENT_RING + 16) | 8u);
    operational = op;
    ports = max_ports;
    events=event;event_phys=dma+DMA_EVENT_RING;event_next=1;event_cycle=1;
    erdp_base=interrupter;doorbells=base+doorbell/4;dcbaa=page;
    context_words=(base[0x10/4]&4)?16:8;
    serial_print("USB: xHCI DMA command completed successfully.\r\n");
    if(start_boot_hid()) return "XHCI BOOT HID POLLING READY";
    return "XHCI RUNNING - BOOT HID NOT CONFIGURED";

failed:
    op[USB_COMMAND / 4] = 0;
    if (wait_bits(&op[USB_STATUS / 4], HALTED, HALTED))
        pmm_free_page(dma);
    return "XHCI COMMAND RING FAILED";
}

static void log_connections(void)
{
    static const char digits[] = "0123456789";
    unsigned connected = 0;
    for (unsigned i = 0; i < ports; i++)
        connected += xhci_port_connected(i);

    char count[4];
    unsigned cursor = 0;
    if (connected >= 100)
        count[cursor++] = digits[connected / 100];
    if (connected >= 10)
        count[cursor++] = digits[(connected / 10) % 10];
    count[cursor++] = digits[connected % 10];
    count[cursor] = 0;

    serial_print("USB: Connected root ports: ");
    serial_print(count);
    serial_print("\r\n");
}

void xhci_init(int enabled)
{
    const pci_device_t *device = find_xhci();
    if (!device)
        return;

    if (!enabled) {
        status = "XHCI FOUND - SELECT USB TEST AT BOOT";
        serial_print("USB: xHCI available through USB Test boot entry.\r\n");
        return;
    }

    uint64_t address = pci_mmio_bar0(device);
    volatile uint32_t *base = address ? mmio_map_boot_window(address, MMIO_LENGTH) : 0;
    if (!base) {
        status = "XHCI MMIO UNAVAILABLE";
    } else {
        uint16_t original = pci_read_command(device);
        int ownership_taken = 0;
        pci_write_command(device, original | 2u);
        status = start_controller(device, base, &ownership_taken);
        if (!operational)
            pci_write_command(device, ownership_taken ? (original & ~4u) : original);
    }
    serial_print("USB: ");
    serial_print(status);
    serial_print("\r\n");
    if (operational)
        log_connections();
}

const char *xhci_status(void)
{
    return status;
}

unsigned xhci_port_count(void)
{
    return ports;
}

int xhci_port_connected(unsigned port)
{
    return port < ports && (operational[(PORT_BASE + port * PORT_STRIDE) / 4] & 1);
}
