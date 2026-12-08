#include <assert.h>
#include <string.h>
#include "nvidia_falcon.h"
#include "nvidia_fw_auth.h"
#include "wifi_sha256.h"
/* Mock Falcon: models auto-incrementing IMEM/DMEM ports, tags, start and halt. */
typedef struct {
    uint32_t imem[0x8000/4],dmem[0x8000/4],tags[64];
    unsigned imem_ptr,dmem_ptr,writes,reads,polls_to_halt,polls;
    uint32_t cpuctl,bootvec,mbox0,mbox1,result;
    int started,order_ok,tamper_halt;
} mock;
static uint32_t rd(void *c,unsigned o){
    mock *m=c;m->reads++;
    if(o==NVIDIA_FALCON_CPUCTL){
        if(m->started&&m->polls++>=m->polls_to_halt)m->cpuctl=NVIDIA_FALCON_CPUCTL_HALTED;
        return m->cpuctl;
    }
    if(o==NVIDIA_FALCON_MAILBOX0)return m->started?m->result:m->mbox0;
    return 0;
}
static void wr(void *c,unsigned o,uint32_t v){
    mock *m=c;m->writes++;
    switch(o){
    case NVIDIA_FALCON_IMEMC:m->imem_ptr=(v&0xffffu)/4;break;
    case NVIDIA_FALCON_IMEMD:m->imem[m->imem_ptr++]=v;break;
    case NVIDIA_FALCON_IMEMT:m->tags[(m->imem_ptr*4)/256]=v;break;
    case NVIDIA_FALCON_DMEMC:m->dmem_ptr=(v&0xffffu)/4;break;
    case NVIDIA_FALCON_DMEMD:m->dmem[m->dmem_ptr++]=v;break;
    case NVIDIA_FALCON_MAILBOX0:m->mbox0=v;break;
    case NVIDIA_FALCON_MAILBOX1:m->mbox1=v;break;
    case NVIDIA_FALCON_BOOTVEC:m->bootvec=v;break;
    case NVIDIA_FALCON_CPUCTL:
        if(v&NVIDIA_FALCON_CPUCTL_START){
            /* Everything must be loaded before start. */
            m->order_ok=m->imem[0]!=0&&m->bootvec!=0xdead;
            m->started=1;m->cpuctl=0;m->polls=0;
        }
        break;
    }
}
static int dl(void *c,unsigned us){(void)c;return us!=0;}
static mock m;
static void reset(void){memset(&m,0,sizeof m);m.cpuctl=NVIDIA_FALCON_CPUCTL_HALTED;m.polls_to_halt=3;m.bootvec=0xdead;}
int main(void){
    /* SHA-256 known answer ("abc"). */
    static const uint8_t abc_digest[32]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    uint8_t d[32];wifi_sha256((const uint8_t *)"abc",3,d);assert(!memcmp(d,abc_digest,32));
    nvidia_fw_pin pin={"abc",3,{0}};memcpy(pin.sha256,abc_digest,32);
    assert(nvidia_fw_authenticate(&pin,(const uint8_t *)"abc",3));
    assert(!nvidia_fw_authenticate(&pin,(const uint8_t *)"abd",3));       /* wrong content */
    assert(!nvidia_fw_authenticate(&pin,(const uint8_t *)"abc",2));       /* wrong length  */
    assert(!nvidia_fw_authenticate(0,(const uint8_t *)"abc",3)&&!nvidia_fw_authenticate(&pin,0,3));
    const uint8_t *imgs[2]={(const uint8_t *)"abc",(const uint8_t *)"abd"};size_t sz[2]={3,3};
    nvidia_fw_pin pins[2]={pin,pin};
    assert(!nvidia_fw_authenticate_set(pins,imgs,sz,2));
    imgs[1]=(const uint8_t *)"abc";assert(nvidia_fw_authenticate_set(pins,imgs,sz,2));

    /* Falcon boot against the mock. */
    static uint8_t code[512],data[64];
    for(unsigned i=0;i<sizeof code;i++)code[i]=(uint8_t)(i+1);
    for(unsigned i=0;i<sizeof data;i++)data[i]=(uint8_t)(0xa0+i);
    nvidia_falcon_io io={&m,rd,wr,dl};
    nvidia_falcon_image img={code,sizeof code,0,0x10,data,sizeof data,0x20,0x0,7,9,1000};
    reset();
    assert(nvidia_falcon_boot(&io,&img)&&m.order_ok);
    assert(m.imem[0]==0x04030201u&&m.imem[1]==0x08070605u);
    assert(m.tags[0]==0x10&&m.tags[1]==0x11);
    assert(m.dmem[0x20/4]==0xa3a2a1a0u&&m.mbox1==9);
    /* Bad inputs never touch the device. */
    reset();
    nvidia_falcon_image bad=img;bad.code_offset=4;assert(!nvidia_falcon_boot(&io,&bad)&&!m.writes);
    bad=img;bad.code_bytes=6;assert(!nvidia_falcon_boot(&io,&bad)&&!m.writes);
    bad=img;bad.code_offset=0x20000;assert(!nvidia_falcon_boot(&io,&bad)&&!m.writes);
    bad=img;bad.timeout_us=0;assert(!nvidia_falcon_boot(&io,&bad)&&!m.writes);
    /* Already running processor is refused; unreadable device is refused. */
    reset();m.cpuctl=0;assert(!nvidia_falcon_boot(&io,&img)&&!m.writes);
    reset();m.cpuctl=UINT32_MAX;assert(!nvidia_falcon_boot(&io,&img)&&!m.writes);
    /* Firmware reporting an error, and a hang, both fail. */
    reset();m.result=0x10;assert(!nvidia_falcon_boot(&io,&img));
    reset();m.polls_to_halt=100000;img.timeout_us=100;assert(!nvidia_falcon_boot(&io,&img));
    img.timeout_us=1000;
    /* Authenticated boot: writes nothing unless both pins match. */
    nvidia_fw_pin cp={"code",sizeof code,{0}},dp={"data",sizeof data,{0}};
    wifi_sha256(code,sizeof code,cp.sha256);wifi_sha256(data,sizeof data,dp.sha256);
    reset();assert(nvidia_falcon_boot_authenticated(&io,&img,&cp,&dp));
    reset();code[5]^=1;assert(!nvidia_falcon_boot_authenticated(&io,&img,&cp,&dp)&&!m.writes&&!m.reads);
    code[5]^=1;
    reset();data[0]^=1;assert(!nvidia_falcon_boot_authenticated(&io,&img,&cp,&dp)&&!m.writes);
    data[0]^=1;
    reset();assert(!nvidia_falcon_boot_authenticated(&io,&img,0,&dp)&&!m.writes);
    return 0;
}
