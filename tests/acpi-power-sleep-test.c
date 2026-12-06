#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "acpi_power.h"
#include "cpu_power.h"

int cpu_power_policy_save(cpu_power_saved_policy *saved){(void)saved;return 0;}
int cpu_power_policy_restore(const cpu_power_saved_policy *saved){(void)saved;return 0;}
volatile void *memory_acpi_nvs(uint64_t physical,unsigned bytes){(void)physical;(void)bytes;return 0;}
int acpi_cppc_open(acpi_cppc *out,const aml_value *value,const acpi_cppc_io *io){
    (void)out;(void)value;(void)io;return 0;
}

static const uint8_t aml[]={
    0x5b,0x80,'R','E','G','0',1,0x0a,0x20,0x0a,1,
    0x5b,0x81,0x0b,'R','E','G','0',0,'F','L','D','0',8,
    0x08,0x5c,'_','S','1','_',0x12,0x06,2,0x0a,1,0x0a,2,
    0x14,0x0d,'_','P','T','S',1,0x70,0x68,'F','L','D','0',0xa3,
    0x14,0x0d,'_','W','A','K',1,0x70,0x68,'F','L','D','0',0xa3
};
typedef struct {unsigned events[16],count,writes,allow;uint8_t value;} fixture;
static int region_read(void *p,unsigned space,uint64_t address,uint8_t *value){
    fixture *f=p;if(!f->allow||space!=1||address!=0x20)return 0;*value=f->value;return 1;
}
static int region_write(void *p,unsigned space,uint64_t address,uint8_t value){
    fixture *f=p;if(!f->allow||space!=1||address!=0x20)return 0;
    f->value=value;f->writes++;f->events[f->count++]=10+value;return 1;
}
static int prepare(void *p,unsigned state){fixture *f=p;assert(state==1);f->events[f->count++]=2;return 1;}
static int enter(void *p,unsigned state,unsigned a,unsigned b){fixture *f=p;assert(state==1&&a==1&&b==2);f->events[f->count++]=3;return 1;}
static int resume(void *p,unsigned state){fixture *f=p;assert(state==1);f->events[f->count++]=4;return 1;}
static void rollback(void *p,unsigned state){fixture *f=p;assert(state==1);f->events[f->count++]=5;}
int main(void){
    uint8_t fadt[116]={0},dsdt[36+sizeof(aml)]={0};
    fadt[56]=0;fadt[57]=1;fadt[64]=0;fadt[65]=2;fadt[88]=4;
    for(unsigned i=0;i<sizeof(aml);i++)dsdt[36+i]=aml[i];
    fixture f={.allow=1};aml_region_io io={&f,region_read,region_write};
    acpi_power_configure(fadt,sizeof(fadt),dsdt,sizeof(dsdt));
    acpi_power_bind_aml_io(&io);
    unsigned type_a,type_b;
    assert(acpi_power_aml_available()&&acpi_power_sleep_type(1,&type_a,&type_b));
    assert(type_a==1&&type_b==2&&f.writes==0);
    /* Reconfigure to reset fixture counters and verify firmware hooks surround the platform callbacks. */
    f.count=f.writes=0;f.value=0;
    acpi_power_configure(fadt,sizeof(fadt),dsdt,sizeof(dsdt));acpi_power_bind_aml_io(&io);
    acpi_sleep_ops ops={&f,prepare,enter,resume,rollback};
    assert(acpi_power_sleep(1,&ops)==ACPI_SLEEP_RESUMED);
    const unsigned expected[]={11,2,3,11,4};
    assert(f.count==sizeof(expected)/sizeof(expected[0]));
    for(unsigned i=0;i<f.count;i++)assert(f.events[i]==expected[i]);
    f.count=f.writes=0;f.value=0;f.allow=0;
    assert(acpi_power_sleep(1,&ops)==ACPI_SLEEP_FAILED);
    assert(f.count==0); /* failed _PTS stops before platform entry */
    puts("ACPI optional _PTS/_WAK calls bracket mock sleep and fail closed.");
}
