#include "acpi_pcc.h"
static uint64_t le(const uint8_t *p,unsigned bytes){
    uint64_t v=0;for(unsigned i=0;i<bytes;i++)v|=(uint64_t)p[i]<<(8*i);return v;
}
static int read_reg(acpi_pcc *c,const acpi_pcc_reg *r,uint64_t *v){
    return r->bytes&&c->io.read(c->io.ctx,r->address,r->bytes,v);
}
static int update_reg(acpi_pcc *c,const acpi_pcc_reg *r){
    uint64_t v;return read_reg(c,r,&v)&&c->io.write(c->io.ctx,r->address,r->bytes,(v&r->preserve)|r->set);
}
/* Accept only full-width, aligned SystemMemory GAS registers, with no
 * overlap with the communication payload. Authorization is delegated to IO. */
static int parse_reg(acpi_pcc *c,const uint8_t *p,acpi_pcc_reg *r,uint64_t mask,uint64_t preserve,uint64_t set,int optional){
    r->bytes=0;r->address=le(p+4,8);r->mask=mask;r->preserve=preserve;r->set=set;
    if(!r->address)return optional&&!mask&&!preserve&&!set;
    unsigned access=p[3],width=p[1];
    if(p[0]||p[2]||access>4)return 0;
    unsigned n=access?1u<<(access-1):width/8;
    if(!(n==1||n==2||n==4||n==8)||width!=n*8||r->address%n||r->address>UINT64_MAX-(n-1))return 0;
    uint64_t valid=n==8?UINT64_MAX:(UINT64_C(1)<<(n*8))-1;
    if((mask|preserve|set)&~valid)return 0;
    if(c->length&&r->address<=c->base+c->length-1&&c->base<=r->address+n-1)return 0;
    r->bytes=n;return 1;
}
static int signature_ok(acpi_pcc *c){
    uint64_t sig;
    return !c->length||(c->io.read(c->io.ctx,c->base,4,&sig)&&sig==(0x50434300u|c->id));
}
static int complete(acpi_pcc *c,int *done){
    uint64_t value;
    if(!c->complete.mask){*done=1;return c->type==5;}
    if(!read_reg(c,&c->complete,&value))return 0;
    *done=c->type==5?!(value&c->complete.mask):!!(value&c->complete.mask);return 1;
}
static int no_error(acpi_pcc *c){
    uint64_t v;
    return !c->error.mask||(read_reg(c,&c->error,&v)&&!(v&c->error.mask));
}
static int idle(acpi_pcc *c){
    if(!c||!c->ready||c->failed)return 0;
    if(c->type>=3){
        int done;
        return c->type!=4&&signature_ok(c)&&complete(c,&done)&&done;
    }
    uint64_t signature,status;
    return c->ready&&!c->failed&&c->io.read(c->io.ctx,c->base,4,&signature)&&
           signature==(0x50434300u|c->id)&&
           c->io.read(c->io.ctx,c->base+6,2,&status)&&(status&1)&&!(status&14);
}
static int open_extended(acpi_pcc *c,const uint8_t *e,unsigned id,unsigned flags,const acpi_pcc_io *io){
    unsigned type=e[0],len=e[1];
    if((type==5&&(len<96||le(e+2,2)!=1))||(type!=5&&(len!=164||e[7]||(e[6]&~3u)||le(e+88,8))))return 0;
    c->id=id;c->type=type;c->header=type==5?4:16;c->armed=0;
    c->base=le(e+(type==5?4:8),8);
    c->length=le(e+(type==5?12:16),type==5?8:4);
    if(c->length>1048576||(c->length&&(!c->base||c->base%4||c->length<c->header||
       c->base>UINT64_MAX-(c->length-1)))||(!c->length&&type!=5))return 0;
    acpi_pcc_reg db;
    if(!parse_reg(c,e+20,&db,0,le(e+32,8),le(e+40,8),type==4)||
       (type!=4&&(!db.bytes||!db.set)))return 0;
    c->doorbell=db.address;c->bytes=db.bytes;c->preserve=db.preserve;c->set=db.set;
    if(type==5){
        uint64_t check=le(e+60,8),error=le(e+80,8);
        if(!parse_reg(c,e+48,&c->complete,check,0,0,!check)||
           !parse_reg(c,e+68,&c->error,error,0,0,!error))return 0;
        c->interval_us=le(e+92,4);
        if(!check&&!c->interval_us)return 0;
        c->timeout_us=le(e+88,4)*10+10000u;
    }else{
        c->gsi=(unsigned)le(e+2,4);c->edge=(e[6]&2)!=0;
        if(type==4&&(!(flags&1)||c->gsi<16))return 0;
        uint64_t check=le(e+108,8);
        if(!check||!parse_reg(c,e+96,&c->complete,check,0,0,0)||
           !parse_reg(c,e+116,&c->update,0,le(e+128,8),le(e+136,8),0))return 0;
        /* Level-triggered responders must own an interrupt ACK register. */
        if(type==4&&!c->edge&&!parse_reg(c,e+60,&c->irq_ack,0,le(e+72,8),le(e+80,8),0))return 0;
        if(type==3){
            uint64_t error=le(e+156,8);
            if(!parse_reg(c,e+144,&c->error,error,0,0,!error))return 0;
        }
        uint64_t rate=le(e+52,4);
        c->interval_us=rate?(UINT64_C(60000000)+rate-1)/rate:0;
        uint64_t minimum=le(e+56,4);
        if(minimum>c->interval_us)c->interval_us=minimum;
        c->timeout_us=le(e+48,4)*10+10000u;
    }
    if(c->interval_us>1000000||c->timeout_us>1010000)return 0;
    c->io.ctx=io->ctx;c->io.read=io->read;c->io.write=io->write;c->io.now_us=io->now_us;c->io.relax=io->relax;
    c->ready=1;
    if(!signature_ok(c)||(type!=4&&!idle(c))){c->ready=0;return 0;}
    return 1;
}
int acpi_pcc_open(acpi_pcc *c,const uint8_t *table,size_t len,unsigned id,const acpi_pcc_io *io){
    if(!c)return 0;
    c->ready=0;c->failed=0;c->issued=0;c->header=8;c->armed=0;
    if(!table||len<48||len>1048576||id>255||!io||!io->read||!io->write||!io->now_us||
       table[0]!='P'||table[1]!='C'||table[2]!='C'||table[3]!='T'||le(table+4,4)!=len)return 0;
    unsigned sum=0;for(size_t i=0;i<len;i++)sum+=table[i];if(sum&255)return 0;
    const uint8_t *entry=0;
    for(size_t off=48,i=0;off<len;i++){
        if(len-off<2||table[off+1]<2||table[off+1]>len-off)return 0;
        if(i==id)entry=table+off;
        off+=table[off+1];
    }
    if(!entry||entry[0]>5)return 0;
    if(entry[0]>=3)return open_extended(c,entry,id,(unsigned)le(table+36,4),io);
    if(entry[1]!=(entry[0]==2?90:62))return 0;
    /* Types 1 and 2 use the generic shared-memory layout. This backend
     * never requests a completion interrupt; unexpected IRQ/notification
     * status is rejected rather than acknowledging an unowned interrupt. */
    if(entry[0]&&(entry[6]&~3u))return 0;
    uint64_t base=le(entry+8,8),length=le(entry+16,8),db=le(entry+28,8);
    unsigned access=entry[27],width=entry[25];
    if(entry[24]||entry[26]||!base||base%8||length<=8||length>1048576||
       base>UINT64_MAX-(length-1)||!db||access>4)return 0;
    unsigned bytes=access?1u<<(access-1):width/8;
    if(!(bytes==1||bytes==2||bytes==4||bytes==8)||width!=bytes*8||db%bytes||
       db>UINT64_MAX-(bytes-1))return 0;
    /* A doorbell cannot alias any byte of the communication region. */
    if(db<=base+length-1&&base<=db+bytes-1)return 0;
    uint64_t preserve=le(entry+36,8),set=le(entry+44,8);
    uint64_t mask=bytes==8?UINT64_MAX:((UINT64_C(1)<<(bytes*8))-1);
    if(!set||((preserve|set)&~mask))return 0;
    uint64_t rate=le(entry+56,4),minimum=le(entry+60,2);
    uint64_t interval=rate?(60000000u+rate-1)/rate:0;
    if(minimum>interval)interval=minimum;
    uint64_t latency=le(entry+52,4);
    /* Bounded conservative implementation; reject excessively slow channels. */
    if(interval>1000000u||latency>100000u)return 0;
    c->base=base;c->length=length;c->doorbell=db;c->preserve=preserve;c->set=set;
    c->interval_us=interval;c->timeout_us=latency*10+10000u;
    c->id=id;c->type=entry[0];c->bytes=bytes;c->io.ctx=io->ctx;c->io.read=io->read;c->io.write=io->write;
    c->io.now_us=io->now_us;c->io.relax=io->relax;c->ready=1;
    if(!idle(c)){c->ready=0;return 0;}
    return 1;
}
static int wait_interval(acpi_pcc *c){
    if(!c->issued)return 1;
    for(unsigned i=0;i<1000000;i++){
        if(c->io.now_us(c->io.ctx)-c->last_complete>=c->interval_us)return 1;
        if(c->io.relax)c->io.relax(c->io.ctx);
    }
    return 0;
}
static int ring(acpi_pcc *c){
    uint64_t old;
    return c->bytes&&c->io.read(c->io.ctx,c->doorbell,c->bytes,&old)&&
        c->io.write(c->io.ctx,c->doorbell,c->bytes,(old&c->preserve)|c->set);
}
static int wait_complete(acpi_pcc *c){
    uint64_t start=c->io.now_us(c->io.ctx);
    for(unsigned i=0;i<1000000;i++){
        int done;
        if(!complete(c,&done))break;
        uint64_t elapsed=c->io.now_us(c->io.ctx)-start;
        if(done&&(c->type!=5||c->complete.mask||elapsed>=c->interval_us)){
            __atomic_thread_fence(__ATOMIC_SEQ_CST);
            c->last_complete=c->io.now_us(c->io.ctx);c->issued=1;
            if(no_error(c))return 1;
            break;
        }
        if(elapsed>=c->timeout_us)break;
        if(c->io.relax)c->io.relax(c->io.ctx);
    }
    c->failed=1;return 0;
}
static int extended_command(acpi_pcc *c,unsigned command){
    if(!idle(c)||!wait_interval(c)||!idle(c))return 0;
    if(!c->io.write(c->io.ctx,c->base+4,4,0)||
       !c->io.write(c->io.ctx,c->base+8,4,c->length-12)||
       !c->io.write(c->io.ctx,c->base+12,4,command)){
        c->failed=1;return 0;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    int done;
    if(!update_reg(c,&c->update)||!complete(c,&done)||done||!ring(c)){c->failed=1;return 0;}
    return wait_complete(c);
}
int acpi_pcc_hw_command(acpi_pcc *c){
    if(!c||c->type!=5||!idle(c)||!wait_interval(c)||!idle(c))return 0;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if(!ring(c)){c->failed=1;return 0;}
    return wait_complete(c);
}
int acpi_pcc_responder_arm(acpi_pcc *c){
    int done;
    if(!c||c->type!=4||!c->ready||c->failed||c->armed||!signature_ok(c)||
       !complete(c,&done)||done)return 0;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if(!update_reg(c,&c->update)){c->failed=1;return 0;}
    c->armed=1;return 1;
}
int acpi_pcc_responder_service(acpi_pcc *c,int (*handle)(void *,uint32_t,uint64_t,size_t),void *ctx){
    int done;uint64_t flags,len,cmd;
    if(!c||c->type!=4||!c->ready||c->failed||!c->armed||!handle||!complete(c,&done)||done)return 0;
    if(!c->edge&&!update_reg(c,&c->irq_ack)){c->failed=1;return 0;}
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if(!signature_ok(c)||!c->io.read(c->io.ctx,c->base+4,4,&flags)||(flags&~UINT64_C(1))||
       !c->io.read(c->io.ctx,c->base+8,4,&len)||len<4||len>c->length-12||
       !c->io.read(c->io.ctx,c->base+12,4,&cmd)||cmd>UINT32_MAX||
       !handle(ctx,(uint32_t)cmd,c->base+16,(size_t)(len-4))){
        c->failed=1;return 0;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if(!update_reg(c,&c->update)||((flags&1)&&c->bytes&&!ring(c))){c->failed=1;return 0;}
    return 1;
}
int acpi_pcc_command(acpi_pcc *c,unsigned command){
    if(!c||command>1||c->type>=4)return 0;
    if(c->type==3)return extended_command(c,command);
    uint64_t old,status;
    if(!c||command>1||!idle(c)||!wait_interval(c)||!idle(c)||
       !c->io.read(c->io.ctx,c->doorbell,c->bytes,&old))return 0;
    /* Ownership transfers at the doorbell. Any failure after modifying the
     * header is terminal until a fresh platform-controlled initialization. */
    if(!c->io.write(c->io.ctx,c->base+4,2,command)||
       !c->io.write(c->io.ctx,c->base+6,2,0)){c->failed=1;return 0;}
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if(!c->io.write(c->io.ctx,c->doorbell,c->bytes,(old&c->preserve)|c->set)){c->failed=1;return 0;}
    uint64_t start=c->io.now_us(c->io.ctx);
    for(unsigned i=0;i<1000000;i++){
        if(!c->io.read(c->io.ctx,c->base+6,2,&status))break;
        if(status&1){
            __atomic_thread_fence(__ATOMIC_SEQ_CST);
            c->last_complete=c->io.now_us(c->io.ctx);c->issued=1;
            if(status&14){c->failed=1;return 0;}
            return 1;
        }
        if(c->io.now_us(c->io.ctx)-start>=c->timeout_us)break;
        if(c->io.relax)c->io.relax(c->io.ctx);
    }
    c->failed=1;return 0;
}
static int payload(acpi_pcc *c,uint64_t off,unsigned bytes){
    return c&&idle(c)&&(bytes==1||bytes==2||bytes==4||bytes==8)&&off%bytes==0&&
           c->length>=c->header&&off<=c->length-c->header&&bytes<=c->length-c->header-off&&
           (c->base+c->header+off)%bytes==0;
}
int acpi_pcc_payload_read(acpi_pcc *c,uint64_t off,unsigned bytes,uint64_t *out){
    return out&&payload(c,off,bytes)&&c->io.read(c->io.ctx,c->base+c->header+off,bytes,out);
}
int acpi_pcc_payload_write(acpi_pcc *c,uint64_t off,unsigned bytes,uint64_t value){
    return payload(c,off,bytes)&&c->io.write(c->io.ctx,c->base+c->header+off,bytes,value);
}

int acpi_pcc_regions_allowed(const acpi_pcc *c,int (*allow)(void *,uint64_t,unsigned),void *ctx){
    if(!c||!c->ready||!allow)return 0;
    if(c->length&&!allow(ctx,c->base,(unsigned)c->length))return 0;
    if(c->bytes&&!allow(ctx,c->doorbell,c->bytes))return 0;
    if(c->type>=3){
        const acpi_pcc_reg *r[4]={&c->complete,&c->update,&c->error,&c->irq_ack};
        for(unsigned i=0;i<4;i++){
            if(i==1&&c->type==5)continue;
            if(i==2&&c->type==4)continue;
            if(i==3&&(c->type!=4||c->edge))continue;
            if(r[i]->bytes&&!allow(ctx,r[i]->address,r[i]->bytes))return 0;
        }
    }
    return 1;
}
