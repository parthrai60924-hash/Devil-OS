/* Transitional VirtIO PCI net, legacy split queues, no offloads or MSI-X. */
#include "virtio_net.h"
#include "memory.h"
typedef struct { uint64_t addr; uint32_t len; uint16_t flags,next; } desc;
typedef struct { uint32_t id,len; } used;
typedef struct {
    volatile desc *d;
    volatile uint16_t *avail,*used_idx;
    volatile used *u;
    volatile uint8_t *buf;
    uint64_t buf_phys;
    unsigned n,last;
} queue;
static queue rx,tx;
static uint16_t io;
static uint8_t mac[6];
static int ready,tx_busy;
static uint8_t in8(unsigned o){uint8_t v;__asm__ volatile("inb %w1,%0":"=a"(v):"Nd"((uint16_t)(io+o)));return v;}
static uint16_t in16(unsigned o){uint16_t v;__asm__ volatile("inw %w1,%0":"=a"(v):"Nd"((uint16_t)(io+o)));return v;}
static uint32_t in32(unsigned o){uint32_t v;__asm__ volatile("inl %w1,%0":"=a"(v):"Nd"((uint16_t)(io+o)));return v;}
static void out8(unsigned o,uint8_t v){__asm__ volatile("outb %0,%w1"::"a"(v),"Nd"((uint16_t)(io+o)):"memory");}
static void out16(unsigned o,uint16_t v){__asm__ volatile("outw %0,%w1"::"a"(v),"Nd"((uint16_t)(io+o)):"memory");}
static void out32(unsigned o,uint32_t v){__asm__ volatile("outl %0,%w1"::"a"(v),"Nd"((uint16_t)(io+o)):"memory");}
static void fence(void){__asm__ volatile("mfence":::"memory");}
static int reset(void){out8(18,0);for(unsigned i=0;i<1000000;i++){if(!in8(18))return 1;__asm__ volatile("pause");}return 0;}
static void offer(queue *q,unsigned id){
    unsigned at=q->avail[1];
    q->avail[2+at%q->n]=(uint16_t)id;
    fence(); q->avail[1]=(uint16_t)(at+1); fence();
}
static int setup(queue *q,unsigned index,unsigned slots){
    out16(14,(uint16_t)index);
    unsigned n=in16(12);
    if(!n || n>256 || (n&(n-1)) || in32(8))return 0;
    if(slots>n)slots=n;
    unsigned used_off=(16*n+6+2*n+4095)&~4095u;
    unsigned ring_pages=(used_off+6+8*n+4095)/4096;
    unsigned pages=ring_pages+(slots+1)/2;
    uint64_t p=pmm_alloc_contiguous(pages),h=memory_get_hhdm_offset();
    if(!p)return 0;
    if(p/4096>UINT32_MAX){for(unsigned i=0;i<pages;i++)pmm_free_page(p+4096u*i);return 0;}
    volatile uint8_t *v=(volatile uint8_t *)(h+p);
    for(unsigned i=0;i<pages*4096;i++)v[i]=0;
    q->n=n;q->last=0;q->d=(volatile desc *)v;
    q->avail=(volatile uint16_t *)(v+16*n);
    q->avail[0]=1;
    q->used_idx=(volatile uint16_t *)(v+used_off+2);
    q->u=(volatile used *)(v+used_off+4);
    q->buf=v+ring_pages*4096;
    q->buf_phys=p+ring_pages*4096;
    out32(8,(uint32_t)(p/4096));
    return 1;
}
int virtio_net_init(const pci_device_t *d){
    if(ready||!d||d->vendor_id!=0x1af4||d->device_id!=0x1000||!memory_get_hhdm_offset())return 0;
    io=pci_io_bar0(d);if(!io||io>0xff00)return 0;
    uint16_t old=pci_read_command(d);
    pci_write_command(d,(old|1u|0x400u)&~4u);
    if(!reset())goto fail;
    out8(18,1);out8(18,3);
    if(!(in32(0)&(1u<<5)))goto fail;
    out32(4,1u<<5);
    for(unsigned i=0;i<6;i++)mac[i]=in8(20+i);
    if(mac[0]&1)goto fail;
    unsigned any=0;for(unsigned i=0;i<6;i++)any|=mac[i];if(!any)goto fail;
    if(!setup(&rx,0,8)||!setup(&tx,1,1))goto fail;
    unsigned count=rx.n<8?rx.n:8;
    for(unsigned i=0;i<count;i++){
        rx.d[i].addr=rx.buf_phys+2048u*i;rx.d[i].len=2048;rx.d[i].flags=2;offer(&rx,i);
    }
    tx.d[0].addr=tx.buf_phys;
    pci_write_command(d,old|1u|4u|0x400u);
    out8(18,7);if(in8(18)&0x80)goto fail;
    out16(16,0);ready=1;tx_busy=0;return 1;
fail:
    reset();pci_write_command(d,old&~4u);return 0; /* retain any DMA pages */
}
const uint8_t *virtio_net_mac(void){return ready?mac:0;}
int virtio_net_send(const uint8_t *p,unsigned n){
    if(!ready||!p||n<14||n>1518)return 0;
    if(tx_busy){if(*tx.used_idx==(uint16_t)tx.last)return 0;fence();if(tx.u[tx.last%tx.n].id!=0){ready=0;reset();return 0;}tx.last=(uint16_t)(tx.last+1);tx_busy=0;}
    for(unsigned i=0;i<10;i++)tx.buf[i]=0;
    for(unsigned i=0;i<n;i++)tx.buf[10+i]=p[i];
    tx.d[0].len=n+10;tx.d[0].flags=0;offer(&tx,0);tx_busy=1;out16(16,1);return 1;
}
unsigned virtio_net_receive(uint8_t *p,unsigned cap){
    if(!ready||!p||*rx.used_idx==(uint16_t)rx.last)return 0;
    fence();unsigned id=rx.u[rx.last%rx.n].id,len=rx.u[rx.last%rx.n].len;
    rx.last=(uint16_t)(rx.last+1);
    if(id>=rx.n||id>=8||len>2048){ready=0;reset();return 0;}
    unsigned n=0;
    if(len>=24&&len<=1528&&len-10<=cap){n=len-10;for(unsigned i=0;i<n;i++)p[i]=rx.buf[id*2048u+10+i];}
    offer(&rx,id);out16(16,0);return n;
}
