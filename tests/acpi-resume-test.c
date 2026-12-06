#include "acpi_resume.h"
#include <assert.h>
#include <stdio.h>
static acpi_cpu_context ctx;
static acpi_resume_registry r;
static unsigned trace[16],n,fail_suspend,fail_resume;
static int suspend_dev(void *p){unsigned id=*(unsigned *)p;trace[n++]=id;return id!=fail_suspend;}
static int resume_dev(void *p){unsigned id=*(unsigned *)p;trace[n++]=id+10;return id!=fail_resume;}
int main(void){
    int resumed=acpi_cpu_capture(&ctx);
    if(!resumed)acpi_cpu_restore(&ctx,7);
    assert(resumed==7);
    unsigned ids[]={1,2,3};
    for(unsigned i=0;i<3;i++)assert(acpi_resume_add(&r,(acpi_resume_device){&ids[i],suspend_dev,resume_dev}));
    assert(acpi_resume_suspend(&r));assert(r.asleep==7&&trace[0]==3&&trace[1]==2&&trace[2]==1);
    fail_resume=2;assert(!acpi_resume_devices(&r));assert(r.asleep==6&&trace[3]==11&&trace[4]==12);
    fail_resume=0;assert(acpi_resume_devices(&r));assert(!r.asleep&&trace[5]==12&&trace[6]==13);
    n=0;fail_suspend=2;assert(!acpi_resume_suspend(&r));assert(!r.asleep&&trace[0]==3&&trace[1]==2&&trace[2]==13);
    puts("CPU continuation round trip and device suspend/resume ordering passed.");
}
