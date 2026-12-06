#include "aml.h"
#include "acpi_sleep.h"
#include <assert.h>
#include <stdio.h>
static aml_namespace ns;
static const uint8_t program[]={
  0x08,'V','A','L','0',0x0a,5,
  0x08,0x5c,'_','S','1','_',0x12,0x06,2,0x0a,1,0x0a,2,
  0x14,0x11,'M','T','H','0',1,0x70,0x68,0x60,0xa4,0x72,0x60,'V','A','L','0',0
};
typedef struct {unsigned step, fail, rollback;uint16_t control,status;unsigned writes, wake, polls;} mock;
static int prep(void *p,unsigned s){mock *m=p;assert(s==1||s==3);assert(m->step++==0);return m->fail!=1;}
static int enter(void *p,unsigned s,unsigned a,unsigned b){mock *m=p;assert(s==1||s==3);assert(a==1&&b==2&&m->step++==1);return m->fail!=2;}
static int resume(void *p,unsigned s){mock *m=p;assert(s==1||s==3);assert(m->step++==2);return m->fail!=3;}
static void rollback(void *p,unsigned s){mock *m=p;assert(s==1||s==3);m->rollback++;}
static uint16_t readpm(void *p,uint16_t port){mock *m=p;assert(port==0x100||port==0x104);if(port==0x100)return m->control;if((m->control&0x2000)&&++m->polls>=2&&m->wake)m->status|=0x8000;return m->status;}
static void writepm(void *p,uint16_t port,uint16_t v){mock *m=p;assert(port==0x100||port==0x104);m->writes++;if(port==0x100)m->control=v;else m->status&=~v;}
int main(void){
    assert(aml_load(&ns,program,sizeof(program)));
    unsigned a,b;assert(aml_sleep_types(&ns,1,&a,&b)&&a==1&&b==2);assert(!aml_sleep_types(&ns,3,&a,&b));
    aml_value v;uint64_t arg=7;assert(aml_eval(&ns,"MTH0",&arg,1,&v)&&v.count==1&&v.item[0]==12);
    assert(!aml_eval(&ns,"MTH0",0,0,&v));
    assert(!aml_load(&ns,program,sizeof(program)-1));assert(!ns.count);
    uint8_t fake[]={0x11,0x09,0x08,'_','S','1','_',0x12,2,0};assert(!aml_load(&ns,fake,sizeof(fake)));
    uint8_t dup[]={8,'A','B','C','D',1,8,'A','B','C','D',0};assert(!aml_load(&ns,dup,sizeof(dup)));
    for(unsigned i=0;i<=3;i++){mock m={.fail=i};acpi_sleep_ops o={&m,prep,enter,resume,rollback};int r=acpi_sleep_transition(&o,1,1,2);assert(r==(i?ACPI_SLEEP_FAILED:ACPI_SLEEP_RESUMED));assert(m.rollback==(i!=0));}
    mock m={.control=1,.status=0x8000,.wake=1};acpi_pm_io io={&m,readpm,writepm,0};acpi_s1_config c={0x100,0,0x104,0,1,2};
    assert(acpi_s1_cycle(&io,&c,5));assert(m.control==1&&m.status==0&&m.writes==5);
    m=(mock){.control=1};assert(!acpi_s1_cycle(&io,&c,2));assert(m.control==1);
    m=(mock){.control=0};assert(!acpi_s1_cycle(&io,&c,2)&&m.writes==0);
    puts("ACPI AML subset, S1 mock wake and sleep/resume rollback tests passed.");
}
