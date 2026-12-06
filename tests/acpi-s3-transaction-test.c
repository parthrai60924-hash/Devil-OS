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
    puts("ACPI S3 transaction preparation, FACS cleanup and device resume retry tests passed (mock platform).");
}
