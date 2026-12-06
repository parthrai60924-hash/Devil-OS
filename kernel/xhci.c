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
    DMA_COMMAND_RING = 0x100, DMA_EVENT_RING = 0x200, DMA_ERST = 0x600,
    RING_SIZE = 64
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
    uint64_t first = timer_monotonic_ticks();
    for (unsigned i = 0; i < 5000000; i++) {
        if ((*reg & mask) == expected)
            return 1;
        if (timer_monotonic_ticks() - first >= 100)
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


/* Bounded polling host: one controller, up to 16 device slots, 4 KiB DMA
 * buffers and serialized commands. A timed-out DMA page is never recycled. */
enum { SLOT_LIMIT=16, MAX_ENDPOINTS=31 };
typedef struct { volatile uint32_t *p; uint64_t phys; unsigned next,cycle; } trb_ring;
typedef struct { uint32_t a,b,c,d; } xevent;
typedef struct {
    trb_ring ring;
    unsigned packet, protocol, interface, alternate, report_size, live, first, kind, payload, stalled, interval, burst;
    uint64_t phys,pending;
    volatile uint8_t *buf;
} endpoint;
typedef struct {
    unsigned slot,root,speed,route,depth,parent,parent_port,hub,hub_ports,active,failed,configuration;
    uint16_t hub_seen;
    uint8_t interface_seen[256],interface_alt[256],printer_protocol[256];
    uint64_t orphan_dma[64];unsigned orphan_count;
    unsigned bot_in,bot_out,bot_ready;
    uint32_t bot_last_lba,bot_tag;
    uint64_t bot_generation;
    uint64_t input_phys,output_phys,control_phys;
    volatile uint32_t *input,*output;
    volatile uint8_t *buffer;
    endpoint ep[MAX_ENDPOINTS+1];
} usb_slot;
static usb_slot devices[SLOT_LIMIT+1];
static trb_ring commands;
static volatile uint32_t *events,*erdp_base,*doorbells,*dcbaa;
static uint64_t event_phys;
static unsigned event_next,event_cycle,context_words,slot_limit,host_failed;
static uint8_t root_seen[256];
static uint64_t topology_tick,storage_generation;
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
    if(++event_next==RING_SIZE){event_next=0;event_cycle^=1;}
    write_address(erdp_base,0x18,(event_phys+16*event_next)|8u);
    return 1;
}
static uint64_t event_pointer(const xevent *e){return ((uint64_t)e->b<<32)|(e->a&~15u);}
static int new_ring(trb_ring *r){
    if(!alloc_dma(&r->phys,&r->p))return 0;
    r->next=0;r->cycle=1;ring_link(r);return 1;
}
static volatile uint32_t *ictx(usb_slot *d,unsigned i){return d->input+i*context_words;}
static void copy_slot(usb_slot *d){for(unsigned i=0;i<context_words;i++)ictx(d,1)[i]=d->output[i];}
static void arm_report(usb_slot *d,unsigned id){
    endpoint *p=&d->ep[id];
    p->pending=push_trb(&p->ring,p->phys,p->report_size,(1u<<10)|(1u<<5)|(1u<<2));
    doorbells[d->slot]=id;
}
static void dispatch(const xevent *e){
    unsigned s=e->d>>24,id=(e->d>>16)&31;
    if(((e->d>>10)&63)!=32||!s||s>slot_limit||id<2)return;
    usb_slot *d=&devices[s];endpoint *p=&d->ep[id];
    if(!d->active||!p->live||event_pointer(e)!=p->pending)return;
    unsigned code=e->c>>24,remain=e->c&0xffffffu;
    if((code!=1&&code!=13)||remain>p->report_size){p->live=0;p->stalled=code==6;usb_desktop_disconnect_source(s*32+id);return;}
    unsigned n=p->report_size-remain;uint8_t bytes[1024];
    for(unsigned j=0;j<n;j++)bytes[j]=p->buf[j];
    int valid=p->protocol==1?usb_desktop_keyboard_report_source(s*32+id,bytes,n):usb_desktop_mouse_report_source(s*32+id,bytes,n);
    if(valid&&!(p->first&1)){p->first|=1;serial_print("USB: xHCI boot HID report received.\r\n");}
    if(valid&&p->protocol==1&&!(p->first&2)){
        unsigned pressed=0;for(unsigned j=2;j<n;j++)pressed|=bytes[j];
        if(pressed){p->first|=2;serial_print("USB: xHCI boot keyboard key report received.\r\n");}
    }
    if(valid&&p->protocol==2&&n>=3&&(bytes[1]||bytes[2])&&!(p->first&4)){
        p->first|=4;serial_print("USB: xHCI boot mouse movement report received.\r\n");
    }
    arm_report(d,id);
}
static int wait_event(unsigned type,uint64_t address,xevent *e){
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<10000000;i++){
        if(take_event(e)){
            if(((e->d>>10)&63)==type&&event_pointer(e)==address)return 1;
            dispatch(e);
        }
        if(timer_monotonic_ticks()-start>=200)break;
        __asm__ volatile("pause");
    }
    return 0;
}
static int command(unsigned type,uint64_t parameter,unsigned slot,xevent *e){
    if(host_failed)return 0;
    uint64_t trb=push_trb(&commands,parameter,0,(type<<10)|(slot<<24));
    doorbells[0]=0;
    if(!wait_event(33,trb,e)){host_failed=1;return 0;}
    return (e->c>>24)==1;
}
static void make_ep(volatile uint32_t *c,trb_ring *r,unsigned type,unsigned packet,unsigned interval,unsigned burst,unsigned payload){
    c[0]=(interval<<16)|((payload>>16)<<24);
    c[1]=((type==1||type==5)?0:3u<<1)|(type<<3)|(burst<<8)|(packet<<16);
    c[2]=(uint32_t)r->phys|1;c[3]=r->phys>>32;
    c[4]=(type==4?8u:packet)|((payload&65535u)<<16);
}
static int control(usb_slot *d,uint8_t bm,uint8_t req,uint16_t value,uint16_t index,unsigned length,unsigned *actual){
    if(length>4096||d->failed||host_failed)return 0;
    if(actual)*actual=0;
    trb_ring *r=&d->ep[1].ring;
    uint64_t setup=(uint64_t)bm|((uint64_t)req<<8)|((uint64_t)value<<16)|((uint64_t)index<<32)|((uint64_t)length<<48);
    unsigned in=(bm&0x80)!=0;
    push_trb(r,setup,8,(2u<<10)|(1u<<6)|(length?((in?3u:2u)<<16):0));
    uint64_t data=0;
    if(length)data=push_trb(r,d->control_phys,length,(3u<<10)|(in?1u<<16:0)|(1u<<2));
    uint64_t last=push_trb(r,0,0,(4u<<10)|(1u<<5)|((!length||!in)?1u<<16:0));
    doorbells[d->slot]=1;
    unsigned received=length;
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<10000000;i++){
        xevent e;
        if(take_event(&e)){
            if(((e.d>>10)&63)==32&&(e.d>>24)==d->slot&&((e.d>>16)&31)==1){
                unsigned code=e.c>>24,remain=e.c&0xffffffu;
                uint64_t ptr=event_pointer(&e);
                if(ptr==data&&code==13&&remain<=length)received=length-remain;
                else if(ptr==last&&code==1){if(actual)*actual=received;return 1;}
                else break;
            }else dispatch(&e);
        }
        if(timer_monotonic_ticks()-start>=200)break;
        __asm__ volatile("pause");
    }
    d->failed=1;return 0;
}
static unsigned reset_port(unsigned p){
    volatile uint32_t *reg=operational+(PORT_BASE+p*PORT_STRIDE)/4;
    uint32_t v=*reg;unsigned ps=(v>>10)&15;
    if(!(v&1)||ps<1||ps>4)return 0;
    /* SuperSpeed link training normally enables the port automatically. */
    if(ps==4 && (v&2))return ps;
    *reg=(v&(1u<<9))|(1u<<4);
    if(!wait_bits(reg,(1u<<4)|(1u<<1),1u<<1))return 0;
    ps=(*reg>>10)&15;return ps>=1&&ps<=4?ps:0;
}
static void release_slot(unsigned slot){
    usb_slot *d=&devices[slot];
    if(!d->slot)return;
    d->active=0;d->failed=1;
    for(unsigned i=1;i<=slot_limit;i++)
        if(devices[i].slot&&devices[i].parent==slot){release_slot(i);if(devices[i].slot)return;}
    xevent e;
    if(host_failed||!command(10,0,slot,&e))return;
    for(unsigned i=0;i<RING_SIZE&&take_event(&e);i++)dispatch(&e);
    write_address(dcbaa,slot*8,0);fence();
    for(unsigned i=1;i<=MAX_ENDPOINTS;i++){
        endpoint *p=&d->ep[i];
        if(p->protocol)usb_desktop_disconnect_source(slot*32+i);
        if(p->ring.phys)pmm_free_page(p->ring.phys);
        if(p->phys)pmm_free_page(p->phys);
    }
    if(d->input_phys)pmm_free_page(d->input_phys);
    if(d->output_phys)pmm_free_page(d->output_phys);
    if(d->control_phys)pmm_free_page(d->control_phys);
    for(unsigned i=0;i<d->orphan_count;i++)if(d->orphan_dma[i])pmm_free_page(d->orphan_dma[i]);
    /* Byte clear avoids compiler-generated freestanding memset. */
    volatile uint8_t *raw=(volatile uint8_t *)d;
    for(unsigned i=0;i<sizeof(*d);i++)raw[i]=0;
    serial_print("USB: xHCI slot released.\r\n");
}
static int child_slot(unsigned root,unsigned parent,unsigned port){
    for(unsigned i=1;i<=slot_limit;i++)
        if(devices[i].slot&&devices[i].root==root&&devices[i].parent==parent&&
           devices[i].parent_port==port)return (int)i;
    return 0;
}
static int hub_status(usb_slot *d,unsigned port,unsigned *state,unsigned *change){
    unsigned n;
    if(!control(d,0xa3,0,0,port,4,&n)||n!=4)return 0;
    *state=d->buffer[0]|(unsigned)d->buffer[1]<<8;
    if(change)*change=d->buffer[2]|(unsigned)d->buffer[3]<<8;
    return 1;
}
static void delay_ticks(unsigned ticks){
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<10000000&&timer_monotonic_ticks()-start<ticks;i++)__asm__ volatile("pause");
}
static int enumerate(unsigned root,unsigned speed,unsigned route,unsigned depth,unsigned parent,unsigned port);
static int probe_bot(usb_slot *d,unsigned out,unsigned in);
static int bot_fixture_write_test(usb_slot *d);
/* USB printer subclass 1, unidirectional or bidirectional byte stream. */
static uint8_t printer_protocol(const volatile uint8_t *interface){
    if(interface[5]!=7||interface[6]!=1)return 0;
    uint8_t protocol=interface[7];
    return (protocol==1||protocol==2)&&interface[4]==protocol?protocol:0;
}
static int scan_hub_ports(usb_slot *d){
    for(unsigned p=1;p<=d->hub_ports&&!host_failed;p++){
        unsigned s=0,change=0;
        if(!hub_status(d,p,&s,&change))return 0;
        int old=child_slot(d->root,d->slot,p);
        if(old&&(!(s&1)||(change&1)||!(s&2)))release_slot((unsigned)old);
        if(!(s&1)||(change&1))d->hub_seen&=~(1u<<p);
        if(change&1)if(!control(d,0x23,1,16,p,0,0))return 0;
        if(!(s&1)||(d->hub_seen&(1u<<p))||child_slot(d->root,d->slot,p))continue;
        d->hub_seen|=1u<<p;
        if(!control(d,0x23,3,4,p,0,0))return 0;
        for(unsigned tries=0;tries<20;tries++){
            delay_ticks(2);
            if(!hub_status(d,p,&s,&change))return 0;
            if((s&3)==3&&!(s&16))break;
        }
        if((s&3)!=3||(s&16))continue;
        if(change&16)if(!control(d,0x23,1,20,p,0,0))return 0;
        unsigned speed=d->speed==4?4:(s&(1u<<9))?2:(s&(1u<<10))?3:1;
        enumerate(d->root,speed,d->route|(p<<(4*d->depth)),d->depth+1,d->slot,p);
    }
    return 1;
}
static int scan_hub(usb_slot *d){
    unsigned n,ss=d->speed==4;
    if(!control(d,0xa0,6,ss?0x2a00:0x2900,0,12,&n)||n<7)return 0;
    unsigned count=d->buffer[2],power=d->buffer[5],chars=d->buffer[3];
    if(!count||count>15||d->depth>=5)return 0;
    d->hub=1;d->hub_ports=count;
    clear_words(d->input,1024);copy_slot(d);ictx(d,0)[1]=1;
    ictx(d,1)[0]|=1u<<26;ictx(d,1)[1]|=count<<24;
    if(!ss&&d->speed==3)ictx(d,1)[2]|=((chars>>5)&3)<<16;
    xevent e;if(!command(12,d->input_phys,d->slot,&e))return 0;
    if(ss&&!control(d,0x20,12,d->depth,0,0,0))return 0;
    for(unsigned p=1;p<=count;p++)if(!control(d,0x23,3,8,p,0,0))return 0;
    delay_ticks(power/5+2);
    return scan_hub_ports(d);
}
static int enumerate(unsigned root,unsigned speed,unsigned route,unsigned depth,unsigned parent,unsigned port){
    xevent e;if(!command(9,0,0,&e))return 0;
    unsigned slot=e.d>>24;if(!slot||slot>slot_limit)return 0;
    usb_slot *d=&devices[slot];if(d->slot){host_failed=1;return 0;}d->slot=slot;d->root=root;d->speed=speed;d->route=route;d->depth=depth;d->parent=parent;d->parent_port=port;
    volatile uint32_t *buf;
    if(!alloc_dma(&d->output_phys,&d->output)||!alloc_dma(&d->input_phys,&d->input)||
       !alloc_dma(&d->control_phys,&buf)||!new_ring(&d->ep[1].ring))goto fail;
    d->buffer=(volatile uint8_t *)buf;
    write_address(dcbaa,slot*8,d->output_phys);
    unsigned packet=speed==4?512:speed==3?64:8;
    ictx(d,0)[1]=3;ictx(d,1)[0]=route|(speed<<20)|(1u<<27);ictx(d,1)[1]=(root+1)<<16;
    if(parent&&speed<=2){
        usb_slot *h=&devices[parent];
        if(h->speed==3)ictx(d,1)[2]=parent|(port<<8);
        else ictx(d,1)[2]=h->output[2]&65535u;
    }
    make_ep(ictx(d,2),&d->ep[1].ring,4,packet,0,0,0);
    if(!command(11,d->input_phys,slot,&e))goto fail;
    unsigned got;
    if(!control(d,0x80,6,0x100,0,8,&got)||got<8||d->buffer[1]!=1)goto fail;
    unsigned mps=d->buffer[7];
    if(speed==4){if(mps!=9)goto fail;}
    else if(speed==1&&(mps==8||mps==16||mps==32||mps==64)&&mps!=packet){
        clear_words(d->input,1024);ictx(d,0)[1]=2;ictx(d,2)[1]=mps<<16;
        if(!command(13,d->input_phys,slot,&e))goto fail;
    }else if(mps!=packet)goto fail;
    unsigned is_hub=d->buffer[4]==9;
    if(!control(d,0x80,6,0x200,0,9,&got)||got<9||d->buffer[1]!=2)goto fail;
    unsigned total=d->buffer[2]|(unsigned)d->buffer[3]<<8;
    if(total<9||total>4096)goto fail;
    if(!control(d,0x80,6,0x200,0,total,&got)||got!=total)goto fail;
    volatile uint8_t *cfg=d->buffer;
    unsigned configuration=cfg[5],highest=1,add=1,protocol=0,iface=0,alternate=0;
    unsigned bot=0,bot_iface=256,bot_in=0,bot_out=0;
    clear_words(d->input,1024);copy_slot(d);
    for(unsigned i=0;i<total;){
        unsigned len=cfg[i];if(total-i<2||len<2||len>total-i)goto fail;
        unsigned type=cfg[i+1];
        if(type==4){
            if(len<9)goto fail;
            iface=cfg[i+2];alternate=cfg[i+3];protocol=0;
            if(!alternate){
                if(d->interface_seen[iface])goto fail;
                d->interface_seen[iface]=1;
                d->printer_protocol[iface]=printer_protocol(cfg+i);
            }
            bot=!alternate&&cfg[i+5]==8&&cfg[i+6]==6&&cfg[i+7]==0x50;
            if(bot&&bot_iface==256)bot_iface=iface;
            if(cfg[i+3]==0&&cfg[i+5]==3&&cfg[i+6]==1&&(cfg[i+7]==1||cfg[i+7]==2))protocol=cfg[i+7];
            if(cfg[i+3]==0&&cfg[i+5]==9)is_hub=1;
        }else if(type==5){
            if(len<7)goto fail;
            unsigned addr=cfg[i+2],kind=cfg[i+3]&3,number=addr&15,in=addr>>7;
            unsigned id=number*2+in,mp=cfg[i+4]|(unsigned)cfg[i+5]<<8,interval=0,burst=0,payload=0;
            if(!alternate&&number&&!(addr&0x70)&&!(add&(1u<<id))&&mp&&mp<=1024&&
               ((kind==2&&speed!=2&&mp<=(speed==4?1024u:speed==3?512u:64u))||(kind==3&&mp<=(speed==2?8u:speed==1?64u:1024u))||(kind==1&&speed!=2&&mp<=(speed==1?1023u:1024u)))){
                if(kind==3||kind==1){
                    if(!cfg[i+6]||(protocol&&kind==3&&in&&mp<(protocol==1?8u:3u)))goto fail;
                    if(speed>=3||kind==1){if(cfg[i+6]>16)goto fail;interval=cfg[i+6]-1+(speed==1?3:0);if(interval>15){i+=len;continue;}}
                    else {unsigned x=cfg[i+6];while(x>1){x>>=1;interval++;}interval+=3;}
                    payload=mp;
                }
                if(speed==4){
                    unsigned j=i+len;
                    if(total-j<6||cfg[j]<6||cfg[j]>total-j||cfg[j+1]!=48)goto fail;
                    burst=cfg[j+2];if(burst>15)goto fail;
                    if(kind==3||kind==1){payload=cfg[j+4]|(unsigned)cfg[j+5]<<8;if(!payload||payload>mp*(burst+1))goto fail;}
                    if(kind==1&&(burst||(cfg[j+3]&3)||payload>mp)){i+=len;continue;}
                }
                endpoint *p=&d->ep[id];
                if(!new_ring(&p->ring)||!alloc_dma(&p->phys,&buf))goto fail;
                p->buf=(volatile uint8_t *)buf;p->packet=mp;p->kind=kind;p->payload=payload;p->interface=iface;p->alternate=alternate;p->interval=interval;p->burst=burst;
                if(kind==2&&bot&&iface==bot_iface){if(in)bot_in=addr;else bot_out=addr;}
                if(kind==3&&in&&protocol){p->protocol=protocol;p->interface=iface;p->report_size=protocol==1?8:mp;}
                make_ep(ictx(d,id+1),&p->ring,kind+(in?4:0),mp,interval,burst,payload);
                add|=1u<<id;if(id>highest)highest=id;
            }
        }
        i+=len;
    }
    if(!configuration)goto fail;
    d->configuration=configuration;
    if(add!=1){
        ictx(d,0)[1]=add;ictx(d,1)[0]=(ictx(d,1)[0]&~(31u<<27))|(highest<<27);
        if(!command(12,d->input_phys,slot,&e))goto fail;
    }
    if(!control(d,0,9,configuration,0,0,0))goto fail;
    d->active=1;
    if(speed==4)serial_print("USB: xHCI SuperSpeed device configured.\r\n");
    for(unsigned id=2;id<=highest;id++){
        endpoint *p=&d->ep[id];
        if(p->protocol){
            if(!control(d,0x21,11,0,p->interface,0,0))goto fail;
            p->live=1;arm_report(d,id);
            serial_print(p->protocol==1?"USB: xHCI boot keyboard configured.\r\n":"USB: xHCI boot mouse configured.\r\n");
        }
    }
    if(is_hub){if(!scan_hub(d))goto fail;serial_print("USB: xHCI hub enumerated.\r\n");}
    if((speed==1||speed==3||speed==4)&&bot_in&&bot_out&&probe_bot(d,bot_out,bot_in)){
        serial_print(speed==4?"USB: xHCI SuperSpeed read-only bulk inquiry verified.\r\n":speed==3?"USB: xHCI HighSpeed read-only bulk inquiry verified.\r\n":"USB: xHCI FullSpeed read-only bulk inquiry verified.\r\n");
        uint8_t sector[1024];
        if(xhci_storage_read_blocks(d->slot,0,2,sector)){
            static const char marker[]="DEVIL-XHCI-READ-TEST";
            unsigned match=1;
            for(unsigned i=0;i<sizeof(marker)-1;i++)if(sector[i]!=(uint8_t)marker[i])match=0;
            if(match){
                unsigned second=1;static const char next[]="DEVIL-XHCI-SECOND-SECTOR";
                for(unsigned i=0;i<sizeof(next)-1;i++)if(sector[512+i]!=(uint8_t)next[i])second=0;
                if(second)serial_print("USB: xHCI multi-sector read verified.\r\n");
            }
            if(match)serial_print(speed==4?"USB: xHCI SuperSpeed fixture sector verified.\r\n":speed==3?"USB: xHCI HighSpeed fixture sector verified.\r\n":"USB: xHCI FullSpeed fixture sector verified.\r\n");
        }
        if(bot_fixture_write_test(d))serial_print("USB: xHCI disposable write, flush and readback verified.\r\n");
    }
    return 1;
fail:
    release_slot(slot);
    return 0;
}
int xhci_device_info(unsigned slot,unsigned *speed,unsigned *root_port,unsigned *route){
    if(!slot||slot>slot_limit||!devices[slot].active)return 0;
    usb_slot *d=&devices[slot];
    if(speed)*speed=d->speed;
    if(root_port)*root_port=d->root+1;
    if(route)*route=d->route;
    return 1;
}
unsigned xhci_device_count(void){
    unsigned n=0;for(unsigned s=1;s<=slot_limit;s++)n+=devices[s].active!=0;return n;
}
int xhci_control_transfer(unsigned slot,unsigned request_type,unsigned request,unsigned value,unsigned index,void *data,unsigned length,unsigned *actual){
    if(actual)*actual=0;
    if(!slot||slot>slot_limit||request_type>255||request>255||value>65535||index>65535||length>4096||(length&&!data))return 0;
    if(!(request_type&0x60)&&!(request_type&0x80)&&(request==5||request==9||request==11||((request_type&31)==2&&request==1)))return 0;
    usb_slot *d=&devices[slot];
    if(!d->active||d->failed||host_failed)return 0;
    uint8_t *bytes=data;
    if(!(request_type&128))for(unsigned i=0;i<length;i++)d->buffer[i]=bytes[i];
    unsigned n;
    if(!control(d,request_type,request,value,index,length,&n))return 0;
    if(request_type&128)for(unsigned i=0;i<n;i++)bytes[i]=d->buffer[i];
    if(actual)*actual=n;
    return 1;
}
static int orphan_add(usb_slot *d,uint64_t phys){
    if(!phys||d->orphan_count>=64)return 0;
    d->orphan_dma[d->orphan_count++]=phys;return 1;
}
static void orphan_remove(usb_slot *d,uint64_t phys){
    for(unsigned i=0;i<d->orphan_count;i++)if(d->orphan_dma[i]==phys){
        d->orphan_dma[i]=d->orphan_dma[--d->orphan_count];d->orphan_dma[d->orphan_count]=0;return;
    }
}
static void free_alt_candidate(usb_slot *d,endpoint *p){
    if(p->ring.phys){pmm_free_page(p->ring.phys);orphan_remove(d,p->ring.phys);}
    if(p->phys){pmm_free_page(p->phys);orphan_remove(d,p->phys);}
    p->ring.phys=p->phys=0;
}
static void free_alt_candidates(usb_slot *d,endpoint *candidate){
    for(unsigned id=2;id<=MAX_ENDPOINTS;id++)free_alt_candidate(d,&candidate[id]);
}
static int same_endpoint_settings(const endpoint *a,const endpoint *b){
    return a->packet==b->packet&&a->kind==b->kind&&a->payload==b->payload&&
        a->interval==b->interval&&a->burst==b->burst;
}
static int alt_candidate_alloc(usb_slot *d,endpoint *p){
    volatile uint32_t *buf;
    if(!new_ring(&p->ring))return 0;
    if(!orphan_add(d,p->ring.phys)){pmm_free_page(p->ring.phys);p->ring.phys=0;return 0;}
    if(!alloc_dma(&p->phys,&buf))return 0;
    if(!orphan_add(d,p->phys)){pmm_free_page(p->phys);p->phys=0;return 0;}
    p->buf=(volatile uint8_t *)buf;return 1;
}
static int read_configuration(usb_slot *d,volatile uint8_t **cfg,unsigned *total){
    unsigned n;
    if(!d->configuration||!control(d,0x80,6,0x200,0,9,&n)||n<9||d->buffer[1]!=2)return 0;
    unsigned size=d->buffer[2]|(unsigned)d->buffer[3]<<8;
    if(size<9||size>4096||!control(d,0x80,6,0x200,0,size,&n)||n!=size||d->buffer[5]!=d->configuration)return 0;
    *cfg=d->buffer;*total=size;return 1;
}
/* Parse and allocate one alternate setting without changing the live slot. */
static int build_alt_endpoints(usb_slot *d,unsigned wanted_iface,unsigned wanted_alt,
                               endpoint *candidate,uint32_t *mask,uint8_t *printer){
    volatile uint8_t *cfg;unsigned total;
    if(!read_configuration(d,&cfg,&total))return 0;
    unsigned iface=256,alt=256,expected=0,found=0,count=0,bits=0;
    for(unsigned i=0;i<total;){
        unsigned len=cfg[i];if(total-i<2||len<2||len>total-i)return 0;
        unsigned type=cfg[i+1],advance=len;
        if(type==4){
            if(len<9)return 0;
            iface=cfg[i+2];alt=cfg[i+3];
            if(iface==wanted_iface&&alt==wanted_alt){
                if(found)return 0;
                found=1;expected=cfg[i+4];
                *printer=printer_protocol(cfg+i);
            }
        }else if(type==5&&found&&iface==wanted_iface&&alt==wanted_alt){
            if(len<7)return 0;
            unsigned address=cfg[i+2],kind=cfg[i+3]&3,number=address&15,in=address>>7;
            unsigned id=number*2+in,packet=cfg[i+4]|(unsigned)cfg[i+5]<<8;
            unsigned interval=0,burst=0,payload=0;
            if(!number||(address&0x70)||id<2||id>MAX_ENDPOINTS||kind==0||!packet||packet>1024||
               (bits&(1u<<id))||
               !((kind==2&&d->speed!=2&&packet<=(d->speed==4?1024u:d->speed==3?512u:64u))||
                 (kind==3&&packet<=(d->speed==2?8u:d->speed==1?64u:1024u))||
                 (kind==1&&d->speed!=2&&packet<=(d->speed==1?1023u:1024u))))return 0;
            if(kind==3||kind==1){
                if(!cfg[i+6])return 0;
                if(d->speed>=3||kind==1){
                    if(cfg[i+6]>16)return 0;
                    interval=cfg[i+6]-1+(d->speed==1?3:0);
                    if(interval>15)return 0;
                }else{
                    unsigned x=cfg[i+6];while(x>1){x>>=1;interval++;}interval+=3;
                }
                payload=packet;
            }
            if(d->speed==4){
                unsigned j=i+len;
                if(total-j<6||cfg[j]<6||cfg[j]>total-j||cfg[j+1]!=48)return 0;
                advance+=cfg[j];burst=cfg[j+2];
                if(burst>15)return 0;
                if(kind==3||kind==1){payload=cfg[j+4]|(unsigned)cfg[j+5]<<8;
                    if(!payload||payload>packet*(burst+1))return 0;}
                if(kind==1&&(burst||(cfg[j+3]&3)||payload>packet))return 0;
                if(kind==3&&cfg[j+3])return 0;
                if(kind==2&&(cfg[j+3]||cfg[j+4]||cfg[j+5]))return 0;
            }
            endpoint *p=&candidate[id];
            p->packet=packet;p->kind=kind;p->payload=payload;p->interface=wanted_iface;p->alternate=wanted_alt;
            p->interval=interval;p->burst=burst;
            if(!alt_candidate_alloc(d,p))return 0;
            bits|=1u<<id;count++;
        }
        i+=advance;
    }
    if(!found||count!=expected)return 0;
    *mask=bits;return 1;
}
int xhci_set_interface(unsigned slot,unsigned interface_number,unsigned alternate_setting){
    if(!slot||slot>slot_limit||interface_number>255||alternate_setting>255||host_failed)return 0;
    usb_slot *d=&devices[slot];
    if(!d->active||d->failed||!d->interface_seen[interface_number])return 0;
    if(d->interface_alt[interface_number]==alternate_setting)return 1;
    endpoint candidate[MAX_ENDPOINTS+1];
    for(unsigned i=0;i<=MAX_ENDPOINTS;i++){
        volatile uint8_t *p=(volatile uint8_t *)&candidate[i];
        for(unsigned j=0;j<sizeof(endpoint);j++)p[j]=0;
    }
    uint32_t new_mask=0;
    uint8_t printer=0;
    if(!build_alt_endpoints(d,interface_number,alternate_setting,candidate,&new_mask,&printer)){
        free_alt_candidates(d,candidate);return 0;
    }
    uint32_t drop_mask=0,preserve_mask=0;unsigned highest=1;
    for(unsigned id=2;id<=MAX_ENDPOINTS;id++){
        endpoint *old=&d->ep[id];
        if((new_mask&(1u<<id))&&old->packet&&old->interface==interface_number&&same_endpoint_settings(old,&candidate[id])){
            free_alt_candidate(d,&candidate[id]);new_mask&=~(1u<<id);preserve_mask|=1u<<id;
        }
        if(old->packet&&old->interface==interface_number){
            if(old->live){free_alt_candidates(d,candidate);return 0;}
            if(!(preserve_mask&(1u<<id)))drop_mask|=1u<<id;
        }else if(old->packet&&id>highest)highest=id;
        if((new_mask&(1u<<id))&&old->packet&&old->interface!=interface_number){
            free_alt_candidates(d,candidate);return 0;
        }
        if((preserve_mask&(1u<<id))&&id>highest)highest=id;
        if((new_mask&(1u<<id))&&id>highest)highest=id;
    }
    /* The xHC must accept the endpoint set before the USB SET_INTERFACE request. */
    clear_words(d->input,1024);copy_slot(d);
    ictx(d,0)[0]=drop_mask;
    ictx(d,0)[1]=1u|new_mask; /* slot context plus replacement endpoints */
    ictx(d,1)[0]=(ictx(d,1)[0]&~(31u<<27))|(highest<<27);
    for(unsigned id=2;id<=MAX_ENDPOINTS;id++)if(new_mask&(1u<<id)){
        endpoint *p=&candidate[id];
        make_ep(ictx(d,id+1),&p->ring,p->kind+((id&1)?4:0),p->packet,p->interval,p->burst,p->payload);
    }
    xevent e;
    if(!command(12,d->input_phys,slot,&e)){
        d->failed=1;
        if(!host_failed)free_alt_candidates(d,candidate); /* timeout DMA remains reserved */
        return 0;
    }
    for(unsigned id=2;id<=MAX_ENDPOINTS;id++){
        endpoint *old=&d->ep[id];
        if(old->packet&&old->interface==interface_number){
            if(preserve_mask&(1u<<id)){old->alternate=alternate_setting;continue;}
            if(old->protocol)usb_desktop_disconnect_source(slot*32+id);
            if(old->ring.phys)pmm_free_page(old->ring.phys);
            if(old->phys)pmm_free_page(old->phys);
            old->ring.phys=old->phys=0;
            if(new_mask&(1u<<id)){
                orphan_remove(d,candidate[id].ring.phys);orphan_remove(d,candidate[id].phys);
                *old=candidate[id];candidate[id].ring.phys=candidate[id].phys=0;
            }else{
                volatile uint8_t *p=(volatile uint8_t *)old;
                for(unsigned j=0;j<sizeof(*old);j++)p[j]=0;
            }
        }else if(new_mask&(1u<<id)){
            orphan_remove(d,candidate[id].ring.phys);orphan_remove(d,candidate[id].phys);
            *old=candidate[id];candidate[id].ring.phys=candidate[id].phys=0;
        }
    }
    if(!control(d,0x01,11,alternate_setting,interface_number,0,0)){
        d->failed=1;return 0;
    }
    d->interface_alt[interface_number]=(uint8_t)alternate_setting;
    d->printer_protocol[interface_number]=printer;
    return 1;
}
/* A stall is different from a timeout: controller has completed the TD
 * and halted the endpoint. Reset it and advance the dequeue pointer, but
 * never automatically replay an application transfer. */
static int recover_stall(usb_slot *d,unsigned id){
    endpoint *p=&d->ep[id];xevent e;
    if(!p->stalled||d->failed||host_failed)return 0;
    unsigned addr=(id/2)|((id&1)?0x80:0);
    if(!control(d,0x02,1,0,addr,0,0))return 0;
    uint64_t trb=push_trb(&commands,0,0,(14u<<10)|(id<<16)|(d->slot<<24));
    doorbells[0]=0;
    if(!wait_event(33,trb,&e)){host_failed=1;return 0;}
    if((e.c>>24)!=1){d->failed=1;return 0;}
    uint64_t dequeue=(p->ring.phys+16*p->ring.next)|p->ring.cycle;
    trb=push_trb(&commands,dequeue,0,(16u<<10)|(id<<16)|(d->slot<<24));
    doorbells[0]=0;
    if(!wait_event(33,trb,&e)){host_failed=1;return 0;}
    if((e.c>>24)!=1){d->failed=1;return 0;}
    p->stalled=0;return 1;
}
static int transfer(unsigned slot,unsigned addr,void *data,unsigned length,unsigned *actual,unsigned kind){
    if(actual)*actual=0;
    if(!slot||slot>slot_limit||!data||!length||length>4096||!(addr&15)||(addr&~0x8fu)||host_failed)return 0;
    usb_slot *d=&devices[slot];unsigned id=(addr&15)*2+(addr>>7),in=addr>>7;
    endpoint *p=&d->ep[id];
    if(!d->active||d->failed||!p->packet||p->protocol||p->kind!=kind)return 0;
    if(kind!=2&&length>p->payload)return 0;
    if(p->stalled&&!recover_stall(d,id))return 0;
    uint8_t *bytes=data;
    if(!in)for(unsigned i=0;i<length;i++)p->buf[i]=bytes[i];
    unsigned flags=(1u<<5)|(1u<<2)|(kind==1?((5u<<10)|(1u<<31)):(1u<<10));
    uint64_t trb=push_trb(&p->ring,p->phys,length,flags);
    doorbells[slot]=id;xevent e;
    if(!wait_event(32,trb,&e)||(e.d>>24)!=slot||((e.d>>16)&31)!=id){d->failed=1;return 0;}
    unsigned code=e.c>>24,remain=e.c&0xffffffu;
    if(code==6&&kind!=1){p->stalled=1;return 0;}
    if(kind==1&&code==23)return 0; /* missed service interval */
    if((code!=1&&code!=13)||remain>length){d->failed=1;return 0;}
    unsigned n=length-remain;
    if(in)for(unsigned i=0;i<n;i++)bytes[i]=p->buf[i];
    if(actual)*actual=n;
    return 1;
}
int xhci_bulk_transfer(unsigned slot,unsigned addr,void *data,unsigned length,unsigned *actual){
    return transfer(slot,addr,data,length,actual,2);
}
int xhci_interrupt_transfer(unsigned slot,unsigned addr,void *data,unsigned length,unsigned *actual){
    return transfer(slot,addr,data,length,actual,3);
}
int xhci_isochronous_transfer(unsigned slot,unsigned addr,void *data,unsigned length,unsigned *actual){
    return transfer(slot,addr,data,length,actual,1);
}
int xhci_printer_endpoints(unsigned slot,unsigned iface,unsigned *out,unsigned *in){
    if(!slot||slot>slot_limit||iface>255||host_failed)return 0;
    usb_slot *d=&devices[slot];
    unsigned protocol=d->printer_protocol[iface],bulk_out=0,bulk_in=0;
    if(!d->active||d->failed||!protocol)return 0;
    for(unsigned id=2;id<=MAX_ENDPOINTS;id++){
        const endpoint *ep=&d->ep[id];
        if(!ep->packet||ep->interface!=iface||ep->alternate!=d->interface_alt[iface])continue;
        if(ep->kind!=2)return 0;
        if(id&1){
            if(bulk_in)return 0;
            bulk_in=0x80|(id/2);
        }else{
            if(bulk_out)return 0;
            bulk_out=id/2;
        }
    }
    if(!bulk_out||((protocol==2)!=!!bulk_in))return 0;
    if(out)*out=bulk_out;
    if(in)*in=bulk_in;
    return 1;
}
int xhci_printer_device_id(unsigned slot,unsigned iface,char *id,unsigned capacity){
    if(!id||!capacity||!xhci_printer_endpoints(slot,iface,0,0))return 0;
    usb_slot *d=&devices[slot];
    unsigned actual;
    /* Enumeration selects descriptor index zero. wIndex packs interface
     * number in the high byte and the current alternate in the low byte. */
    unsigned index=(iface<<8)|d->interface_alt[iface];
    unsigned request=capacity>=4095?4096:capacity+1;
    if(!control(d,0xa1,0,0,index,request,&actual)||actual<2)return 0;
    unsigned length=((unsigned)d->buffer[0]<<8)|d->buffer[1];
    if(length<2||length>actual||length-2>=capacity)return 0;
    for(unsigned i=2;i<length;i++)id[i-2]=(char)d->buffer[i];
    id[length-2]=0;
    return 1;
}
int xhci_printer_status(unsigned slot,unsigned iface,uint8_t *status){
    unsigned actual;
    return status&&xhci_printer_endpoints(slot,iface,0,0)&&
           xhci_control_transfer(slot,0xa1,1,0,iface,status,1,&actual)&&actual==1;
}
/* SCSI BOT, one LUN, exact-length commands. Failed commands quarantine
 * the interface; no automatic replay. Writes are restricted to a fixture. */
static uint32_t bot_be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void bot_le32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static int bot_csw_valid(const uint8_t *p,uint32_t tag){
    if(p[0]!='U'||p[1]!='S'||p[2]!='B'||p[3]!='S')return 0;
    for(unsigned i=0;i<4;i++)if(p[4+i]!=(uint8_t)(tag>>(8*i))||p[8+i])return 0;
    return p[12]==0;
}
static int bot_command(usb_slot *d,const uint8_t *cdb,unsigned cn,void *data,unsigned bytes,unsigned in){
    if(!d||!d->active||!d->bot_out||!d->bot_in||(bytes&&!data)||bytes>4096||!cn||cn>16||d->bot_tag==UINT32_MAX)return 0;
    uint8_t cbw[31],csw[13];unsigned n;
    for(unsigned i=0;i<sizeof(cbw);i++)cbw[i]=0;
    cbw[0]='U';cbw[1]='S';cbw[2]='B';cbw[3]='C';
    uint32_t tag=++d->bot_tag;bot_le32(cbw+4,tag);bot_le32(cbw+8,bytes);
    cbw[12]=bytes&&in?0x80:0;cbw[14]=(uint8_t)cn;
    for(unsigned i=0;i<cn;i++)cbw[15+i]=cdb[i];
    if(xhci_bulk_transfer(d->slot,d->bot_out,cbw,sizeof cbw,&n)&&n==sizeof cbw&&
       (!bytes||(xhci_bulk_transfer(d->slot,in?d->bot_in:d->bot_out,data,bytes,&n)&&n==bytes))&&
       xhci_bulk_transfer(d->slot,d->bot_in,csw,sizeof csw,&n)&&n==sizeof csw&&bot_csw_valid(csw,tag))return 1;
    d->bot_ready=0;d->bot_in=0;d->bot_out=0;
    return 0;
}
static int bot_read(usb_slot *d,const uint8_t *cdb,unsigned cn,void *data,unsigned bytes){return bot_command(d,cdb,cn,data,bytes,1);}
static int probe_bot(usb_slot *d,unsigned out,unsigned in){
    static const uint8_t inquiry[6]={0x12,0,0,0,36,0};
    static const uint8_t capacity[10]={0x25,0,0,0,0,0,0,0,0,0};
    uint8_t info[36],cap[8];
    d->bot_in=in;d->bot_out=out;
    if(!bot_read(d,inquiry,sizeof inquiry,info,sizeof info))return 0;
    /* Direct-access block devices only; require exact 512-byte sectors.
     * READ CAPACITY(16) and removable-media sense handling are unsupported. */
    if((info[0]&0xe0)||(info[0]&31)!=0||!bot_read(d,capacity,sizeof capacity,cap,sizeof cap)||
       bot_be32(cap+4)!=512||bot_be32(cap)==UINT32_MAX){
        d->bot_in=0;d->bot_out=0;return 0;
    }
    if(storage_generation==UINT64_MAX){d->bot_in=0;d->bot_out=0;return 0;}
    d->bot_last_lba=bot_be32(cap);d->bot_generation=++storage_generation;d->bot_ready=1;return 1;
}
int xhci_storage_capacity(unsigned slot,uint32_t *last_lba){
    if(!slot||slot>slot_limit||!last_lba||host_failed)return 0;
    usb_slot *d=&devices[slot];
    if(!d->active||d->failed||!d->bot_ready)return 0;
    *last_lba=d->bot_last_lba;return 1;
}
/* A mount handle cannot silently refer to a different device after replug. */
int xhci_storage_identity(unsigned slot,uint64_t *generation,uint32_t *last_lba){
    if(!generation||!xhci_storage_capacity(slot,last_lba)||!devices[slot].bot_generation)return 0;
    *generation=devices[slot].bot_generation;return 1;
}
int xhci_storage_first(unsigned *slot,uint64_t *generation,uint32_t *last_lba){
    if(!slot||!generation||!last_lba)return 0;
    for(unsigned i=1;i<=slot_limit;i++){
        if(xhci_storage_identity(i,generation,last_lba)){*slot=i;return 1;}
    }
    return 0;
}
static int bot_range(uint32_t last,uint32_t lba,unsigned count){
    return count&&count<=8&&lba<=last&&count-1<=last-lba;
}
static void bot_rw_cdb(uint8_t cdb[10],unsigned op,uint32_t lba,unsigned count){
    for(unsigned i=0;i<10;i++)cdb[i]=0;
    cdb[0]=(uint8_t)op;cdb[2]=(uint8_t)(lba>>24);cdb[3]=(uint8_t)(lba>>16);
    cdb[4]=(uint8_t)(lba>>8);cdb[5]=(uint8_t)lba;cdb[7]=(uint8_t)(count>>8);cdb[8]=(uint8_t)count;
}
int xhci_storage_read_blocks(unsigned slot,uint32_t lba,unsigned count,void *sectors){
    uint32_t last;
    if(!sectors||!xhci_storage_capacity(slot,&last)||!bot_range(last,lba,count))return 0;
    uint8_t cdb[10];bot_rw_cdb(cdb,0x28,lba,count);
    return bot_read(&devices[slot],cdb,sizeof cdb,sectors,count*512u);
}
int xhci_storage_read_sector(unsigned slot,uint32_t lba,void *sector){
    return xhci_storage_read_blocks(slot,lba,1,sector);
}
static int fixture_marker(const uint8_t *sector){
    static const char marker[]="DEVIL-XHCI-DISPOSABLE-WRITE-V1";
    for(unsigned i=0;i<512;i++)if(sector[i]!=(i<sizeof(marker)-1?(uint8_t)marker[i]:0))return 0;
    return 1;
}
/* Only exact marked 8 MiB disposable image; only its final sector.
 * Never exposed through the general writable block-device API. */
static int bot_fixture_write_test(usb_slot *d){
    uint8_t expected[512],actual[512],cdb[10];
    static const uint8_t flush[10]={0x35,0,0,0,0,0,0,0,0,0};
    if(!d->bot_ready||d->bot_last_lba!=16383||
       !xhci_storage_read_sector(d->slot,0,actual)||!fixture_marker(actual))return 0;
    for(unsigned i=0;i<512;i++)expected[i]=(uint8_t)(0xa5u^i);
    bot_rw_cdb(cdb,0x2a,16383,1);
    if(!bot_command(d,cdb,sizeof cdb,expected,sizeof expected,0)||
       !bot_command(d,flush,sizeof flush,0,0,0)||
       !xhci_storage_read_sector(d->slot,16383,actual))return 0;
    for(unsigned i=0;i<512;i++)if(actual[i]!=expected[i])return 0;
    return 1;
}
static void poll_topology(void){
    for(unsigned root=0;root<ports&&!host_failed;root++){
        volatile uint32_t *reg=operational+(PORT_BASE+root*PORT_STRIDE)/4;
        uint32_t v=*reg;
        /* Acknowledge only CSC, preserving writable port power and wake bits. */
        if(v&(1u<<17)){*reg=(v&((1u<<9)|(3u<<14)|(7u<<25)))|(1u<<17);root_seen[root]=0;}
        unsigned present=v&1;int old=child_slot(root,0,0);
        if(old&&(!present||(v&(1u<<17)))){
            release_slot((unsigned)old);root_seen[root]=0;
        }
        if(present&&!root_seen[root]&&!child_slot(root,0,0)){
            root_seen[root]=1;
            unsigned speed=reset_port(root);
            if(speed)enumerate(root,speed,0,0,0,0);
        }
        if(!present)root_seen[root]=0;
    }
    for(unsigned s=1;s<=slot_limit&&!host_failed;s++){
        usb_slot *d=&devices[s];
        if(d->active&&d->hub&&!scan_hub_ports(d))d->failed=1;
    }
}
void xhci_poll(void){
    if(!operational||host_failed)return;
    xevent e;for(unsigned i=0;i<RING_SIZE&&take_event(&e);i++)dispatch(&e);
    for(unsigned s=1;s<=slot_limit&&!host_failed;s++){
        usb_slot *d=&devices[s];
        if(d->slot&&d->failed){release_slot(s);continue;}
        if(!d->active)continue;
        for(unsigned id=2;id<=MAX_ENDPOINTS;id++){
            endpoint *p=&d->ep[id];
            if(p->protocol&&p->stalled&&recover_stall(d,id)){p->live=1;arm_report(d,id);}
        }
    }
    uint64_t now=timer_monotonic_ticks();
    if(now-topology_tick>=25){topology_tick=now;poll_topology();}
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
        !max_ports || doorbell < 0x20 || doorbell > MMIO_LENGTH - 4*(SLOT_LIMIT+1) ||
        runtime < 0x20 || runtime > MMIO_LENGTH - 0x40 ||
        length+PORT_BASE+max_ports*PORT_STRIDE>MMIO_LENGTH)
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

    if (!(op[PAGE_SIZES / 4] & 1))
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
    slot_limit=max_slots<SLOT_LIMIT?max_slots:SLOT_LIMIT;
    op[CONFIG / 4] = slot_limit;
    unsigned scratch=((base[2]>>21)&31)*32+((base[2]>>27)&31);
    if(scratch){
        uint64_t array_phys;volatile uint32_t *array;
        if(scratch>512||!alloc_dma(&array_phys,&array))return "XHCI SCRATCHPAD ARRAY UNAVAILABLE";
        for(unsigned i=0;i<scratch;i++){
            uint64_t phys;volatile uint32_t *v;
            if(!alloc_dma(&phys,&v))return "XHCI SCRATCHPAD DMA UNAVAILABLE";
            write_address(array,i*8,phys);
        }
        write_address(page,0,array_phys);
    }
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
    for(unsigned p=0;p<ports&&!host_failed;p++){
        unsigned speed=reset_port(p);
        root_seen[p]=xhci_port_connected(p);
        volatile uint32_t *reg=operational+(PORT_BASE+p*PORT_STRIDE)/4;
        uint32_t v=*reg;if(v&(1u<<17))*reg=(v&((1u<<9)|(3u<<14)|(7u<<25)))|(1u<<17);
        if(speed)enumerate(p,speed,0,0,0,0);
    }
    if(xhci_device_count())return "XHCI DEVICE POLLING READY";
    return "XHCI RUNNING - NO DEVICE CONFIGURED";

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
