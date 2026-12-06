/* Host fixture: exercise DMA ring and event routing without touching hardware. */
#include <assert.h>
#include "../kernel/xhci.c"
static unsigned reports,disconnects;
uint64_t memory_get_hhdm_offset(void){return 0;}
uint64_t pmm_alloc_page(void){return 0;}
void pmm_free_page(uint64_t p){(void)p;}
volatile void *mmio_map_boot_window(uint64_t p,unsigned n){(void)p;(void)n;return 0;}
unsigned pci_device_count(void){return 0;}
const pci_device_t *pci_device_get(unsigned i){(void)i;return 0;}
uint64_t pci_mmio_bar0(const pci_device_t *d){(void)d;return 0;}
uint16_t pci_read_command(const pci_device_t *d){(void)d;return 0;}
void pci_write_command(const pci_device_t *d,uint16_t v){(void)d;(void)v;}
void serial_print(const char *s){(void)s;}
uint64_t timer_get_ticks(void){static uint64_t tick;return tick++;}
int usb_desktop_keyboard_report(const uint8_t *p,size_t n){assert(p&&n==8);reports++;return 1;}
int usb_desktop_mouse_report(const uint8_t *p,size_t n){assert(p&&n==3);reports++;return 1;}
void usb_desktop_disconnect(void){disconnects++;}
static uint32_t rings[3][64],buffers[3][1024],db[32],ev[RING_SIZE*4],erdp[8];
int main(void){
    trb_ring r={rings[0],0x1000,0,1};
    ring_link(&r);
    for(unsigned i=0;i<15;i++)assert(push_trb(&r,i,8,1u<<10)==0x1000+16*i);
    assert(r.next==0&&r.cycle==0&&(rings[0][63]&1)==1);
    push_trb(&r,0,8,1u<<10);assert(!(rings[0][3]&1));
    uint32_t ctx[16]={0};
    make_ep(ctx,&r,6,1024,0,15,0);
    assert(ctx[1]==((3u<<1)|(6u<<3)|(15u<<8)|(1024u<<16)));
    slot_limit=2;doorbells=db;
    for(unsigned s=1;s<=2;s++){
        usb_slot *d=&devices[s];d->active=1;d->slot=s;d->speed=s+2;d->root=s-1;
        endpoint *p=&d->ep[3];p->ring=(trb_ring){rings[s],0x2000+0x1000*s,0,1};
        p->buf=(uint8_t *)buffers[s];p->phys=0x8000+0x1000*s;
        p->protocol=s;p->report_size=s==1?8:3;p->live=1;arm_report(d,3);
    }
    assert(xhci_device_count()==2);
    unsigned speed,root;assert(xhci_device_info(2,&speed,&root,0)&&speed==4&&root==2);
    xevent e={0x4000,0,1u<<24,(32u<<10)|(3u<<16)|(2u<<24)};
    dispatch(&e);assert(reports==1&&devices[1].ep[3].ring.next==1&&devices[2].ep[3].ring.next==2);
    dispatch(&e);assert(reports==1); /* stale completion */
    e.a=0x3000;e.d=(32u<<10)|(3u<<16)|(1u<<24);
    dispatch(&e);assert(reports==2&&!disconnects);
    events=ev;event_phys=0xa000;erdp_base=erdp;event_cycle=1;
    for(unsigned i=0;i<RING_SIZE;i++)ev[i*4+3]=1;
    for(unsigned i=0;i<RING_SIZE;i++)assert(take_event(&e));
    assert(!take_event(&e)&&event_next==0&&event_cycle==0);
    assert(!xhci_bulk_transfer(0,0x81,buffers[0],8,0));
    assert(!xhci_bulk_transfer(1,0x81,buffers[0],8,0)); /* HID, not bulk */
    assert(!xhci_bulk_transfer(1,0x82,buffers[0],4097,0));
    endpoint *b=&devices[1].ep[4];
    b->ring=(trb_ring){rings[0],0x1000,0,1};b->buf=(uint8_t *)buffers[0];b->phys=0xb000;b->packet=512;
    ev[0]=0x1000;ev[1]=0;ev[2]=1u<<24;ev[3]=(32u<<10)|(4u<<16)|(1u<<24);
    uint8_t payload[]={1,2,3};unsigned actual=0;
    assert(xhci_bulk_transfer(1,2,payload,sizeof(payload),&actual)&&actual==3);
    assert(b->buf[0]==1&&b->buf[2]==3&&db[1]==4);
    return 0;
}
