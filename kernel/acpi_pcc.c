#include "acpi_pcc.h"
static uint64_t le(const uint8_t *p,unsigned bytes){
    uint64_t v=0;for(unsigned i=0;i<bytes;i++)v|=(uint64_t)p[i]<<(8*i);return v;
}
static int idle(acpi_pcc *c){
    uint64_t signature,status;
    return c->ready&&!c->failed&&c->io.read(c->io.ctx,c->base,4,&signature)&&
           signature==(0x50434300u|c->id)&&
           c->io.read(c->io.ctx,c->base+6,2,&status)&&(status&1)&&!(status&14);
}
int acpi_pcc_open(acpi_pcc *c,const uint8_t *table,size_t len,unsigned id,const acpi_pcc_io *io){
    if(!c)return 0;
    c->ready=0;c->failed=0;c->issued=0;
    if(!table||len<48||len>1048576||id>255||!io||!io->read||!io->write||!io->now_us||
       table[0]!='P'||table[1]!='C'||table[2]!='C'||table[3]!='T'||le(table+4,4)!=len)return 0;
    unsigned sum=0;for(size_t i=0;i<len;i++)sum+=table[i];if(sum&255)return 0;
    const uint8_t *entry=0;
    for(size_t off=48,i=0;off<len;i++){
        if(len-off<2||table[off+1]<2||table[off+1]>len-off)return 0;
        if(i==id)entry=table+off;
        off+=table[off+1];
    }
    if(!entry||entry[0]>2||entry[1]!=(entry[0]==2?90:62))return 0;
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
int acpi_pcc_command(acpi_pcc *c,unsigned command){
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
           off<=c->length-8&&bytes<=c->length-8-off;
}
int acpi_pcc_payload_read(acpi_pcc *c,uint64_t off,unsigned bytes,uint64_t *out){
    return out&&payload(c,off,bytes)&&c->io.read(c->io.ctx,c->base+8+off,bytes,out);
}
int acpi_pcc_payload_write(acpi_pcc *c,uint64_t off,unsigned bytes,uint64_t value){
    return payload(c,off,bytes)&&c->io.write(c->io.ctx,c->base+8+off,bytes,value);
}
