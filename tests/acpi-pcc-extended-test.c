#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "acpi_pcc.h"
static uint8_t table[212],memory[64];
static uint64_t door,status,err,ack,clock_us;
static unsigned type,stalled,bells,notifications;
static void put(uint8_t *p,unsigned n,uint64_t v){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint64_t get(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static void gas(uint8_t *p,uint64_t a){p[1]=32;p[3]=3;put(p+4,8,a);}
static unsigned make(unsigned t){
    memset(table,0,sizeof(table));memset(memory,0,sizeof(memory));
    type=t;status=t==3?1:0;err=ack=clock_us=door=0;stalled=bells=notifications=0;
    unsigned len=t==5?96:164,total=48+len;memcpy(table,"PCCT",4);put(table+4,4,total);put(table+36,4,1);
    uint8_t *p=table+48;p[0]=(uint8_t)t;p[1]=(uint8_t)len;
    if(t==5){
        put(p+2,2,1);put(p+4,8,0x1000);put(p+12,8,64);
        gas(p+48,0x2004);put(p+60,8,1);
        gas(p+68,0x2008);put(p+80,8,2);
        put(p+88,4,10);put(p+92,4,100);
    }else{
        put(p+2,4,24);put(p+8,8,0x1000);put(p+16,4,64);
        gas(p+96,0x2004);put(p+108,8,1);
        gas(p+116,0x2004);put(p+128,8,0xfffffffe);put(p+136,8,t==4?1:0);
        if(t==4){gas(p+60,0x200c);put(p+80,8,1);}
        else{gas(p+144,0x2008);put(p+156,8,2);}
        put(p+48,4,10);put(p+56,4,100);
    }
    gas(p+20,0x2000);put(p+32,8,0xf0);put(p+40,8,3);
    unsigned sum=0;for(unsigned i=0;i<total;i++)sum+=table[i];table[9]=(uint8_t)(0-sum);
    put(memory,4,0x50434300);return total;
}
static int read_io(void *ctx,uint64_t a,unsigned n,uint64_t *v){
    (void)ctx;
    if(a>=0x1000&&a<0x1040&&n<=0x1040-a){*v=get(memory+a-0x1000,n);return 1;}
    if(n!=4)return 0;
    switch(a){case 0x2000:*v=door;return 1;case 0x2004:*v=status;return 1;case 0x2008:*v=err;return 1;case 0x200c:*v=ack;return 1;default:return 0;}
}
static int write_io(void *ctx,uint64_t a,unsigned n,uint64_t v){
    (void)ctx;
    if(a>=0x1000&&a<0x1040&&n<=0x1040-a){put(memory+a-0x1000,n,v);return 1;}
    if(n!=4)return 0;
    if(a==0x2004){status=v;return 1;}
    if(a==0x200c){ack=v;return 1;}
    if(a!=0x2000)return 0;
    door=v;bells++;
    if(type==3){assert(status==0&&get(memory+8,4)==52);if(!stalled)status=1;}
    if(type==4)assert(status==1);
    if(type==5)status=stalled?1:0;
    return 1;
}
static uint64_t now(void *p){(void)p;return clock_us;}
static void relax(void *p){(void)p;clock_us+=100;}
static int notify(void *p,uint32_t cmd,uint64_t addr,size_t n){
    (void)p;assert(ack==1&&cmd==7&&addr==0x1010&&n==4&&get(memory+16,4)==42);notifications++;return 1;
}
static int allow(void *p,uint64_t addr,unsigned n){(void)p;return addr!=0x2008&&n<=64;}
int main(void){
    const acpi_pcc_io io={0,read_io,write_io,now,relax};
    acpi_pcc c;
    unsigned n=make(3);assert(acpi_pcc_open(&c,table,n,0,&io)&&c.header==16);
    assert(!acpi_pcc_regions_allowed(&c,allow,0));
    assert(acpi_pcc_payload_write(&c,0,4,42)&&get(memory+16,4)==42);
    assert(acpi_pcc_command(&c,1)&&bells==1&&status==1&&get(memory+12,4)==1);
    stalled=1;assert(!acpi_pcc_command(&c,0)&&c.failed&&bells==2);assert(!acpi_pcc_command(&c,0)&&bells==2);
    n=make(4);assert(acpi_pcc_open(&c,table,n,0,&io)&&c.gsi==24);
    assert(!acpi_pcc_command(&c,0)&&!acpi_pcc_hw_command(&c));
    assert(acpi_pcc_responder_arm(&c)&&status==1);
    assert(!acpi_pcc_responder_service(&c,notify,0));
    put(memory+4,4,1);put(memory+8,4,8);put(memory+12,4,7);put(memory+16,4,42);status=0;
    assert(acpi_pcc_responder_service(&c,notify,0)&&status==1&&notifications==1&&bells==1);
    n=make(5);assert(acpi_pcc_open(&c,table,n,0,&io)&&c.header==4);
    assert(!acpi_pcc_command(&c,1));
    assert(acpi_pcc_payload_write(&c,0,4,99)&&get(memory+4,4)==99);
    assert(acpi_pcc_hw_command(&c)&&bells==1);
    err=2;assert(!acpi_pcc_hw_command(&c)&&c.failed);
    return 0;
}
