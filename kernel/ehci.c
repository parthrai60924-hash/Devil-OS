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

/* Serialize DMA submissions, stopping the asynchronous schedule before
 * touching the QH/qTDs. Buffers are contained within one DMA page. */
static int schedule_off(void){
    op[0]&=~(1u<<5);
    return wait_reg(op+1,1u<<15,0,100);
}
static void queue_head(volatile uint32_t *qh,uint32_t p,unsigned addr,unsigned ep,unsigned packet){
    for(unsigned i=0;i<16;i++)qh[i]=0;
    qh[0]=p|2;qh[1]=addr|(ep<<8)|(2u<<12)|(1u<<14)|(1u<<15)|(packet<<16);
    qh[2]=1u<<30;qh[4]=1;qh[5]=1;
}
static int run_td(volatile uint32_t *qh,uint32_t first,volatile uint32_t *last){
    qh[4]=first;qh[5]=1;qh[6]=0;
    barrier();op[0]|=1u<<5;
    int ok=wait_reg(last+2,0x80,0,200)&&!(last[2]&0x7cu);
    if(!schedule_off())return 0;
    barrier();return ok;
}
static int control_req(volatile uint32_t *page,uint32_t p,unsigned addr,
                       uint8_t bm,uint8_t req,uint16_t value,uint16_t index,unsigned len){
    if(len>1024||!schedule_off())return 0;
    volatile uint32_t *qh=page,*setup=page+64,*data=page+80,*status=page+96;
    volatile uint8_t *r=(volatile uint8_t *)(page+128);
    r[0]=bm;r[1]=req;r[2]=value;r[3]=value>>8;r[4]=index;r[5]=index>>8;r[6]=len;r[7]=len>>8;
    queue_head(qh,p,addr,0,64);
    qtd(setup,p+(len?320:384),1,p+512,8,2,0);
    if(len)qtd(data,p+384,p+384,p+576,len,(bm&0x80)?1:0,1);
    qtd(status,1,1,0,0,(!len||!(bm&0x80))?1:0,1);
    if(!run_td(qh,p+256,status)||setup[2]&0xfcu)return 0;
    return !len||(!(data[2]&0xfcu)&&!((data[2]>>16)&0x7fffu));
}
static int bulk(volatile uint32_t *page,uint32_t p,unsigned ep,unsigned in,unsigned packet,
                unsigned length,unsigned *toggle){
    if(!length||length>1024||!schedule_off())return 0;
    volatile uint32_t *qh=page,*td=page+64;
    queue_head(qh,p,1,ep,packet);
    qtd(td,1,1,p+576,length,in,*toggle);
    if(!run_td(qh,p+256,td)||td[2]&0x7cu||((td[2]>>16)&0x7fffu))return 0;
    *toggle^=((length+packet-1)/packet)&1u;
    return 1;
}
static int mass_storage_read(volatile uint32_t *page,uint32_t p){
    volatile uint8_t *b=(volatile uint8_t *)(page+144);
    if(!control_req(page,p,0,0,5,1,0,0)||!delay_ticks(2))return 0;
    if(!control_req(page,p,1,0x80,6,0x200,0,9)||b[1]!=2)return 0;
    unsigned total=b[2]|(unsigned)b[3]<<8;
    if(total<9||total>1024||!control_req(page,p,1,0x80,6,0x200,0,total))return 0;
    unsigned config=b[5],active=0,in=0,out=0,in_mps=0,out_mps=0;
    for(unsigned i=0;i<total;){
        if(total-i<2||b[i]<2||b[i]>total-i)return 0;
        unsigned n=b[i],type=b[i+1];
        if(type==4){
            if(n<9)return 0;
            if(in&&out)break;
            in=out=0;
            active=b[i+3]==0&&b[i+5]==8&&b[i+6]==6&&b[i+7]==0x50;
        }else if(type==5&&active){
            if(n<7)return 0;
            unsigned e=b[i+2],m=b[i+4]|(unsigned)b[i+5]<<8;
            if((b[i+3]&3)==2&&!(e&0x70)&&(e&15)&&m==512){
                if(e&0x80){in=e&15;in_mps=m;}else{out=e&15;out_mps=m;}
            }
        }
        i+=n;
    }
    if(!config||!in||!out||!control_req(page,p,1,0,9,config,0,0))return 0;
    /* BOT CBW: read one 512-byte sector at LBA zero, followed by CSW.
     * No write command is emitted. */
    for(unsigned i=0;i<31;i++)b[i]=0;
    b[0]=0x55;b[1]=0x53;b[2]=0x42;b[3]=0x43;b[4]=1;
    b[9]=2;b[12]=0x80;b[14]=10;b[15]=0x28;b[23]=1;
    unsigned ot=0,it=0;
    if(!bulk(page,p,out,0,out_mps,31,&ot)||!bulk(page,p,in,1,in_mps,512,&it))return 0;
    static const char marker[]="DEVILTEST";
    int match=1;
    for(unsigned i=0;i<sizeof(marker)-1;i++)if(b[i]!=(uint8_t)marker[i])match=0;
    if(!bulk(page,p,in,1,in_mps,13,&it))return 0;
    return match&&b[0]==0x55&&b[1]==0x53&&b[2]==0x42&&b[3]==0x53&&
           b[4]==1&&!b[5]&&!b[6]&&!b[7]&&!b[8]&&!b[9]&&!b[10]&&!b[11]&&!b[12];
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
    if(ok){
        serial_print("USB: EHCI high-speed device descriptor received.\r\n");
        if(mass_storage_read(page,p))serial_print("USB: EHCI bulk storage sector verified.\r\n");
        else serial_print("USB: EHCI bulk storage unavailable or test failed.\r\n");
    }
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
