/* Host fixture: exercise DMA ring and event routing without touching hardware. */
#include <assert.h>
#include "../kernel/xhci.c"
static unsigned reports,disconnects,frees;
uint64_t memory_get_hhdm_offset(void){return 0;}
uint64_t pmm_alloc_page(void){return 0;}
void pmm_free_page(uint64_t p){assert(p);frees++;}
volatile void *mmio_map_boot_window(uint64_t p,unsigned n){(void)p;(void)n;return 0;}
unsigned pci_device_count(void){return 0;}
const pci_device_t *pci_device_get(unsigned i){(void)i;return 0;}
uint64_t pci_mmio_bar0(const pci_device_t *d){(void)d;return 0;}
uint16_t pci_read_command(const pci_device_t *d){(void)d;return 0;}
void pci_write_command(const pci_device_t *d,uint16_t v){(void)d;(void)v;}
void serial_print(const char *s){(void)s;}
uint64_t timer_get_ticks(void){return 0;} /* stalled scheduler PIT */
uint64_t timer_monotonic_ticks(void){static uint64_t tick;return tick++;}
int usb_desktop_keyboard_report_source(unsigned id,const uint8_t *p,size_t n){assert(id==35);assert(p&&n==8);reports++;return 1;}
int usb_desktop_mouse_report_source(unsigned id,const uint8_t *p,size_t n){assert(id==67);assert(p&&n==3);reports++;return 1;}
void usb_desktop_disconnect_source(unsigned id){assert(id==35||id==67);disconnects++;}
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
    b->ring=(trb_ring){rings[0],0x1000,0,1};b->buf=(uint8_t *)buffers[0];b->phys=0xb000;b->packet=512;b->kind=2;
    ev[0]=0x1000;ev[1]=0;ev[2]=1u<<24;ev[3]=(32u<<10)|(4u<<16)|(1u<<24);
    uint8_t payload[]={1,2,3};unsigned actual=0;
    assert(xhci_bulk_transfer(1,2,payload,sizeof(payload),&actual)&&actual==3);
    assert(b->buf[0]==1&&b->buf[2]==3&&db[1]==4);
    /* Periodic transfer type and payload must agree with descriptor. */
    b->kind=1;b->payload=64;
    assert(!xhci_bulk_transfer(1,2,payload,sizeof(payload),&actual));
    assert(!xhci_isochronous_transfer(1,2,payload,65,&actual));
    ev[4]=0x1010;ev[5]=0;ev[6]=1u<<24;ev[7]=(32u<<10)|(4u<<16)|(1u<<24);
    assert(xhci_isochronous_transfer(1,2,payload,sizeof(payload),&actual)&&actual==3);
    assert(((rings[0][7]>>10)&63)==5&&(rings[0][7]>>31)==1);
    /* A stall is recorded, with no replay and no device-wide failure. */
    b->kind=2;
    ev[8]=0x1020;ev[9]=0;ev[10]=6u<<24;ev[11]=(32u<<10)|(4u<<16)|(1u<<24);
    assert(!xhci_bulk_transfer(1,2,payload,sizeof(payload),&actual)&&b->stalled&&!devices[1].failed);
    /* A successful Disable Slot is the prerequisite for freeing DMA. */
    static uint32_t cmd[64],dc[34],ep0ring[64];
    commands=(trb_ring){cmd,0x7000,0,1};dcbaa=dc;
    devices[1].slot=1;devices[1].root=0;devices[1].parent=0;
    assert(child_slot(0,0,0)==1);
    devices[1].ep[1].ring=(trb_ring){ep0ring,0x9000,0,1};
    ev[12]=0x9010;ev[13]=0;ev[14]=1u<<24;ev[15]=(32u<<10)|(1u<<16)|(1u<<24);
    ev[16]=0x7000;ev[17]=0;ev[18]=1u<<24;ev[19]=(33u<<10)|(1u<<24);
    ev[20]=0x7010;ev[21]=0;ev[22]=1u<<24;ev[23]=(33u<<10)|(1u<<24);
    assert(recover_stall(&devices[1],4)&&!b->stalled);
    assert(((cmd[3]>>10)&63)==14&&((cmd[7]>>10)&63)==16&&cmd[4]==0x1031);
    ev[24]=0x7020;ev[25]=0;ev[26]=1u<<24;ev[27]=(33u<<10)|(1u<<24);
    /* Mark remaining synthetic entries unavailable, not real completions. */
    for(unsigned i=7;i<RING_SIZE;i++)ev[i*4+3]=1;
    release_slot(1);assert(frees==5&&!devices[1].slot&&devices[2].active);
    uint8_t csw[13]={'U','S','B','S',0x78,0x56,0x34,0x12};
    assert(bot_csw_valid(csw,0x12345678)&&!bot_csw_valid(csw,0x12345679));
    csw[8]=1;assert(!bot_csw_valid(csw,0x12345678));csw[8]=0;
    csw[12]=1;assert(!bot_csw_valid(csw,0x12345678));
    uint32_t last;assert(!xhci_storage_capacity(0,&last)&&!xhci_storage_read_sector(2,0,payload));
    devices[2].bot_ready=1;devices[2].bot_last_lba=15;
    assert(xhci_storage_capacity(2,&last)&&last==15&&!xhci_storage_read_sector(2,16,payload));
    assert(bot_range(15,8,8)&&!bot_range(15,9,8)&&!bot_range(UINT32_MAX,UINT32_MAX,2)&&!bot_range(15,0,0));
    uint8_t cdb[10];bot_rw_cdb(cdb,0x28,0x12345678,8);
    assert(cdb[0]==0x28&&cdb[2]==0x12&&cdb[5]==0x78&&cdb[8]==8);
    uint8_t marker[512]={0};assert(!fixture_marker(marker));
    static const char label[]="DEVIL-XHCI-DISPOSABLE-WRITE-V1";
    for(unsigned i=0;i<sizeof(label)-1;i++)marker[i]=(uint8_t)label[i];
    assert(fixture_marker(marker));marker[511]=1;assert(!fixture_marker(marker));
    return 0;
}
