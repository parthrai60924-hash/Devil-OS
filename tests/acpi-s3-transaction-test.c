#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "acpi_s3_transaction.h"
static acpi_s3_transaction t;
static acpi_resume_registry r;
static uint8_t facs[64],code[4096];
static unsigned seq[32],count,fail_suspend,fail_resume;
static int suspend_dev(void *p){unsigned id=*(unsigned *)p;seq[count++]=id;return id!=fail_suspend;}
static int resume_dev(void *p){unsigned id=*(unsigned *)p;seq[count++]=id+10;return id!=fail_resume;}
static int prepare(void){return acpi_s3_prepare(&t,&r,facs,sizeof facs,code,sizeof code,0x8000,0x100000,0xffff800000010000ull,0xffffffff80001000ull);}
static unsigned writes,addresses[8],values[8];
static uint16_t read_pm(void *ctx,uint16_t port){
    (void)ctx;
    return port==0x104?1:0;
}
static void write_pm(void *ctx,uint16_t port,uint16_t value){
    (void)ctx;assert(writes<8);
    addresses[writes]=port;values[writes++]=value;
}
static void flush(void *ctx){(void)ctx;assert(t.issued);write_pm(0,0,0);}
static uint8_t ap_page[4096];
static acpi_ap_restart_state ap_state;
static uint64_t clock_us;
static unsigned allow_start,launched;
static int stopped(void *ctx,unsigned id){(void)ctx;assert(id==2);return allow_start;}
static int launch(void *ctx,unsigned id,uint32_t phys){(void)ctx;assert(id==2&&phys==0x9000);seq[count++]=20;launched=1;return 1;}
static int online(void *ctx,unsigned id){(void)ctx;return id==2&&launched;}
static uint64_t now(void *ctx){(void)ctx;return clock_us;}
static void relax(void *ctx){(void)ctx;clock_us+=100;}
int main(void){
    unsigned ids[]={1,2};
    for(unsigned i=0;i<2;i++)assert(acpi_resume_add(&r,(acpi_resume_device){&ids[i],suspend_dev,resume_dev}));
    memcpy(facs,"FACS",4);facs[4]=64;facs[12]=0x34;facs[24]=0x56;facs[32]=1;
    assert(prepare()&&t.prepared&&r.asleep==3&&facs[12]==0&&facs[13]==0x80);
    assert(count==2&&seq[0]==2&&seq[1]==1&&!prepare());
    fail_resume=2;assert(!acpi_s3_finish(&t)&&t.prepared&&!t.saved.armed&&r.asleep==2);
    assert(facs[12]==0x34&&facs[24]==0x56&&seq[2]==11&&seq[3]==12);
    fail_resume=0;assert(acpi_s3_finish(&t)&&!t.prepared&&!r.asleep&&seq[4]==12);
    count=0;fail_suspend=1;assert(!prepare()&&!t.prepared&&!r.asleep&&count==3&&seq[2]==12);
    fail_suspend=0;count=0;facs[0]='X';
    assert(!prepare()&&!t.prepared&&!r.asleep&&count==4&&seq[2]==11&&seq[3]==12);
    facs[0]='F';assert(prepare());facs[0]='X';
    assert(!acpi_s3_finish(&t)&&t.saved.armed&&r.asleep==3);
    facs[0]='F';assert(acpi_s3_finish(&t)&&!r.asleep);
    acpi_s1_config regs={0x104,0x204,0x100,0x200,5,6};
    acpi_pm_io io={0,read_pm,write_pm,0};
    assert(!acpi_s3_request(&t,&regs,&io,flush));
    assert(prepare());
    regs.control_a=0x101;
    assert(!acpi_s3_request(&t,&regs,&io,flush)&&!writes);
    regs.control_a=0x104;
    assert(acpi_s3_request(&t,&regs,&io,flush)&&t.issued);
    unsigned ports[]={0x100,0x200,0x104,0x204,0,0x104,0x204};
    unsigned data[]={0x8000,0x8000,0x1401,0x1800,0,0x3401,0x3800};
    assert(writes==7&&!memcmp(addresses,ports,sizeof(ports))&&!memcmp(values,data,sizeof(data)));
    assert(!acpi_s3_request(&t,&regs,&io,flush)&&!acpi_s3_finish(&t)&&t.saved.armed);
    assert(acpi_s3_finish_after_wake(&t)&&!t.prepared&&!r.asleep&&!acpi_s3_finish_after_wake(&t));
    count=0;assert(prepare());
    const acpi_ap_restart_target ap={2,ap_page,0x9000,0x100000,0xffff800000020000ull,0xffffffff80002000ull};
    const acpi_ap_restart_ops ap_ops={0,stopped,launch,online,now,relax};
    assert(acpi_ap_restart_prepare(&ap_state,&ap,1,0));
    assert(acpi_s3_bind_aps(&t,&ap_state,&ap,&ap_ops,1000));
    assert(!acpi_s3_finish_after_wake(&t)&&t.woke&&r.asleep==3&&count==2);
    assert(!acpi_s3_finish(&t)&&r.asleep==3);
    allow_start=1;assert(acpi_s3_finish_after_wake(&t)&&!t.prepared&&!r.asleep);
    assert(count==5&&seq[2]==20&&seq[3]==11&&seq[4]==12);
    puts("ACPI S3 transaction and AP restart-before-device-resume tests passed (mock platform).");
}
