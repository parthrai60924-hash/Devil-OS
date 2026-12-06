#include <assert.h>
#include <stdint.h>
#include "acpi_cppc.h"
static uint8_t table[138],ram[64];
static unsigned table_len=110;
static unsigned bells,stalled,error;
static uint64_t now,door=0xa0;
static void put(uint8_t *p,unsigned n,uint64_t v){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint64_t get(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static void checksum(void){table[9]=0;unsigned sum=0;for(unsigned i=0;i<table_len;i++)sum+=table[i];table[9]=(uint8_t)(0-sum);}
static int rd(void *ctx,uint64_t addr,unsigned n,uint64_t *out){
    (void)ctx;
    if(addr==0x2000&&n==4){*out=door;return 1;}
    if(addr<0x1000||addr-0x1000>sizeof(ram)||n>sizeof(ram)-(addr-0x1000))return 0;
    *out=get(ram+addr-0x1000,n);return 1;
}
static int wr(void *ctx,uint64_t addr,unsigned n,uint64_t val){
    (void)ctx;
    if(addr==0x2000&&n==4){
        assert(get(ram+6,2)==0&&get(ram+4,2)<=1);
        door=val;bells++;
        if(!stalled)put(ram+6,2,error?5:1);
        return 1;
    }
    if(addr<0x1000||addr-0x1000>sizeof(ram)||n>sizeof(ram)-(addr-0x1000))return 0;
    put(ram+addr-0x1000,n,val);return 1;
}
static uint64_t clock_us(void *ctx){(void)ctx;return now;}
static void relax(void *ctx){(void)ctx;now+=100;}
int main(void){
    table[0]='P';table[1]='C';table[2]='C';table[3]='T';put(table+4,4,table_len);
    uint8_t *e=table+48;e[1]=62;put(e+8,8,0x1000);put(e+16,8,sizeof(ram));
    e[25]=32;e[27]=3;put(e+28,8,0x2000);put(e+36,8,0xf0);put(e+44,8,3);
    put(e+52,4,10);put(e+60,2,500);checksum();
    put(ram,4,0x50434300);put(ram+6,2,1);put(ram+8,4,70);
    acpi_pcc c;
    const acpi_pcc_io io={0,rd,wr,clock_us,relax};
    assert(acpi_pcc_open(&c,table,table_len,0,&io));
    aml_value v={.count=17,.is_package=1,.reg_mask=1u<<7};
    v.item[0]=17;v.item[1]=1;v.item[2]=200;v.item[3]=150;v.item[4]=50;v.item[5]=20;
    v.item[7]=0;v.item[8]=30;v.item[9]=180;v.item[16]=1;v.reg_meta[7]=10|(32u<<8);
    acpi_cppc p;acpi_cppc_info info;
    assert(acpi_cppc_open_pcc(&p,&v,&c)&&bells==1&&door==0xa3);
    assert(acpi_cppc_read(&p,&info)&&info.desired==70&&now>=500);
    assert(!acpi_cppc_set_desired(&p,29));
    assert(acpi_cppc_set_desired(&p,100)&&get(ram+8,4)==100);
    assert(!acpi_pcc_payload_write(&c,56,4,1));
    v.reg_meta[7]|=1u<<24;assert(!acpi_cppc_open_pcc(&p,&v,&c));v.reg_meta[7]&=0xffffff;
    stalled=1;assert(!acpi_pcc_command(&c,0)&&c.failed);
    unsigned before=bells;assert(!acpi_pcc_command(&c,0)&&bells==before);
    stalled=0;error=1;put(ram+6,2,1);assert(acpi_pcc_open(&c,table,table_len,0,&io));
    assert(!acpi_pcc_command(&c,0)&&c.failed);
    error=0;put(ram+6,2,1);
    e[0]=1;checksum();assert(acpi_pcc_open(&c,table,table_len,0,&io)&&c.type==1);
    assert(acpi_pcc_command(&c,0));
    e[0]=2;e[1]=90;table_len=138;put(table+4,4,table_len);checksum();
    assert(acpi_pcc_open(&c,table,table_len,0,&io)&&c.type==2);
    assert(acpi_pcc_command(&c,0));
    put(ram+6,2,3);assert(!acpi_pcc_open(&c,table,table_len,0,&io));put(ram+6,2,1);
    e[0]=3;checksum();assert(!acpi_pcc_open(&c,table,table_len,0,&io));
    e[0]=2;checksum();table[9]++;assert(!acpi_pcc_open(&c,table,table_len,0,&io));
    return 0;
}
