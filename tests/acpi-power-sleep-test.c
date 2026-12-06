#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "acpi_power.h"
#include "cpu_power.h"

int cpu_power_policy_save(cpu_power_saved_policy *saved){(void)saved;return 0;}
int cpu_power_policy_restore(const cpu_power_saved_policy *saved){(void)saved;return 0;}
static uint8_t facs[64]={'F','A','C','S',64};
volatile void *memory_acpi_nvs(uint64_t physical,unsigned bytes){
    return physical==0x80000&&bytes<=sizeof(facs)?facs:0;
}
static int device_ok(void *ctx){(void)ctx;return 1;}
uint64_t timer_monotonic_ticks(void){return 0;}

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
static unsigned policy_fail;
static int policy_save(void *p){fixture *f=p;f->events[f->count++]=6;return 1;}
static int policy_restore(void *p){fixture *f=p;f->events[f->count++]=7;return !policy_fail;}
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
    f.count=0;f.allow=1;
    acpi_cpu_policy_ops policy={&f,policy_save,policy_restore};
    assert(acpi_power_bind_cpu_policy(&policy));
    assert(acpi_power_sleep(1,&ops)==ACPI_SLEEP_RESUMED);
    assert(f.count==7&&f.events[0]==6&&f.events[6]==7);
    f.count=0;policy_fail=1;
    assert(acpi_power_sleep(1,&ops)==ACPI_SLEEP_FAILED);
    assert(f.count==7&&!acpi_power_bind_cpu_policy(&policy));
    assert(acpi_power_sleep(1,&ops)==ACPI_SLEEP_FAILED&&f.count==7);
    policy_fail=0;assert(acpi_power_retry_cpu_policy()&&f.count==8&&f.events[7]==7);
    f.count=0;f.allow=0;
    assert(acpi_power_sleep(1,&ops)==ACPI_SLEEP_FAILED);
    assert(f.count==2&&f.events[0]==6&&f.events[1]==7);
    uint8_t extended_fadt[196]={0};
    extended_fadt[89]=2;extended_fadt[88]=4;
    extended_fadt[65]=2;
    extended_fadt[148]=1;extended_fadt[149]=32;extended_fadt[153]=1;
    extended_fadt[134]=8; /* X_FIRMWARE_CTRL = 0x80000 */
    const uint8_t s3[]={8,'_','S','3','_',0x12,4,2,1,0};
    const acpi_aml_block extra={s3,sizeof(s3)};
    acpi_power_configure_tables(extended_fadt,sizeof(extended_fadt),dsdt,sizeof(dsdt),&extra,1);
    assert(acpi_power_sleep_type(3,&type_a,&type_b)&&type_a==1&&type_b==0);
    acpi_s3_transaction transaction={0};
    acpi_resume_registry registry={0};
    uint8_t page[4096];
    assert(acpi_resume_add(&registry,(acpi_resume_device){0,device_ok,device_ok}));
    assert(acpi_power_s3_prepare(&transaction,&registry,page,sizeof(page),0x8000,0x100000,0x20000,0x30000));
    assert(transaction.facs==facs&&transaction.saved.armed&&registry.asleep==1);
    assert(acpi_s3_finish(&transaction));
    const acpi_aml_block duplicates[]={extra,extra};
    acpi_power_configure_tables(extended_fadt,sizeof(extended_fadt),dsdt,sizeof(dsdt),duplicates,2);
    assert(!acpi_power_aml_available()&&!acpi_power_sleep_type(3,&type_a,&type_b));
    assert(!acpi_power_s3_prepare(&transaction,&registry,page,sizeof(page),0x8000,0x100000,0x20000,0x30000));
    puts("ACPI firmware hooks and platform policy save/restore/retry tests passed.");
}
