#include "acpi_power.h"
#include "timer.h"
#include "aml.h"
#include "acpi_sleep.h"
#include "cpu_power.h"
#include "memory.h"
static uint16_t pm1a,pm1b,reset_port;
static uint8_t reset_value;
static unsigned sleep_a,sleep_b;
static int s5,reset_ok;
static aml_namespace aml;
static int aml_ready;
static unsigned types_a[4],types_b[4];
static unsigned sleep_mask;
static acpi_s1_config s1_config,s3_config;
static uint64_t facs_address;
static const aml_region_io *aml_io;
static const uint8_t *cppc_pcct;
static size_t cppc_pcct_size;
static acpi_pcc cppc_pcc_channel;
static unsigned cppc_pcc_claimed;
void acpi_power_set_pcct(const uint8_t *p,size_t n){if(!cppc_pcc_claimed&&!cppc_pcct){cppc_pcct=p;cppc_pcct_size=n;}}
static acpi_cpu_policy_ops cpu_policy_ops;
static unsigned cpu_policy_pending;
int acpi_power_bind_cpu_policy(const acpi_cpu_policy_ops *ops){
    if(cpu_policy_pending||!ops||!ops->save||!ops->restore)return 0;
    cpu_policy_ops.ctx=ops->ctx;cpu_policy_ops.save=ops->save;cpu_policy_ops.restore=ops->restore;return 1;
}
static int cpu_policy_begin(void){
    if(cpu_policy_pending)return 0;
    if(!cpu_policy_ops.save)return 1;
    if(!cpu_policy_ops.save(cpu_policy_ops.ctx))return 0;
    cpu_policy_pending=1;return 1;
}
int acpi_power_retry_cpu_policy(void){
    if(!cpu_policy_pending)return 1;
    if(!cpu_policy_ops.restore(cpu_policy_ops.ctx))return 0;
    cpu_policy_pending=0;return 1;
}
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const uint8_t *p){return le32(p)|(uint64_t)le32(p+4)<<32;}
static uint16_t gas_io(const uint8_t *p,unsigned width){
    uint64_t address=le64(p+4);
    if(p[0]!=1||p[1]!=width||p[2]|| (p[3]&&p[3]!=(width==8?1:2)) || !address || address>0xffffu-(width/8-1))return 0;
    return (uint16_t)address;
}
static uint32_t event_block(const uint8_t *f,size_t size,unsigned legacy,unsigned extended){
    if(size<extended+12||!le64(f+extended+4))return le32(f+legacy);
    const uint8_t *gas=f+extended;
    uint64_t base=le64(gas+4);
    /* This backend uses separate 16-bit status and enable halves. */
    if(gas[0]!=1||gas[1]!=32||gas[2]||
       (gas[3]&&gas[3]!=2)||base>0xfffc)return UINT32_MAX;
    return (uint32_t)base;
}
static uint16_t in16(uint16_t port){uint16_t v;__asm__ volatile("inw %w1,%0":"=a"(v):"Nd"(port));return v;}
static void out16(uint16_t port,uint16_t v){__asm__ volatile("outw %0,%w1"::"a"(v),"Nd"(port):"memory");}
static void out8(uint16_t port,uint8_t v){__asm__ volatile("outb %0,%w1"::"a"(v),"Nd"(port):"memory");}
void acpi_power_configure(const uint8_t *f,size_t n,const uint8_t *d,size_t dn){
    acpi_power_configure_tables(f,n,d,dn,0,0);
}
void acpi_power_configure_tables(const uint8_t *f,size_t n,const uint8_t *d,size_t dn,
                                 const acpi_aml_block *ssdts,size_t count){
    pm1a=pm1b=reset_port=0;s5=reset_ok=0;aml_ready=0;aml_io=0;sleep_mask=0;s1_config.control_a=0;
    s3_config.control_a=0;facs_address=0;
    if(d&&dn>=36&&count<=ACPI_MAX_SSDTS&&(!count||ssdts)){
        aml_ready=aml_load(&aml,d+36,dn-36);
        for(size_t i=0;aml_ready&&i<count;i++)
            aml_ready=aml_load_table(&aml,ssdts[i].body,ssdts[i].length);
        if(aml_ready){
            for(unsigned state=1;state<=3;state+=2)
                if(aml_sleep_types(&aml,state,&types_a[state],&types_b[state]))
                    sleep_mask|=1u<<state;
        }
    }
    if(!f||n<116)return;
    unsigned flags=le32(f+112);
    if(n>=129&&(flags&(1u<<10))){
        reset_port=gas_io(f+116,8);reset_value=f[128];reset_ok=reset_port!=0;
    }
    if((flags&(1u<<20))||!d||dn<36||f[89]!=2)return;
    uint32_t a=le32(f+64),b=le32(f+68);
    if(n>=184&&le64(f+176))pm1a=gas_io(f+172,16);
    else if(a&&a<=0xfffe)pm1a=(uint16_t)a;
    if(n>=196&&le64(f+188)) {pm1b=gas_io(f+184,16);if(!pm1b)return;}
    else if(b){if(b>0xfffe)return;pm1b=(uint16_t)b;}
    if(!pm1a)return;
    uint32_t ea=event_block(f,n,56,148),eb=event_block(f,n,60,160);
    if(f[88]==4&&ea&&ea<=0xfffc&&eb<=0xfffc&&!!pm1b==!!eb){
        if(sleep_mask&(1u<<3)){
            facs_address=n>=140?le64(f+132):0;
            if(!facs_address)facs_address=le32(f+36);
            s3_config=(acpi_s1_config){pm1a,pm1b,(uint16_t)ea,(uint16_t)eb,types_a[3],types_b[3]};
        }
        if(sleep_mask&2)s1_config=(acpi_s1_config){pm1a,pm1b,(uint16_t)ea,(uint16_t)eb,types_a[1],types_b[1]};
    }
    if(acpi_static_s5(d+36,dn-36,&sleep_a,&sleep_b))s5=1;
}
int acpi_power_s5_available(void){return s5;}
int acpi_power_reset_available(void){return reset_ok;}
int acpi_power_shutdown(void){
    if(!s5)return 0;
    uint16_t a=in16(pm1a);
    if(a==0xffff||!(a&1))return 0; /* do not switch firmware into ACPI mode */
    uint16_t b=pm1b?in16(pm1b):0;
    if(pm1b&&b==0xffff)return 0;
    const uint16_t mask=(7u<<10)|(1u<<13);
    out16(pm1a,(uint16_t)((a&~mask)|(sleep_a<<10)));
    if(pm1b)out16(pm1b,(uint16_t)((b&~mask)|(sleep_b<<10)));
    if(pm1b)out16(pm1b,(uint16_t)((b&~mask)|(sleep_b<<10)|(1u<<13)));
    out16(pm1a,(uint16_t)((a&~mask)|(sleep_a<<10)|(1u<<13)));
    return 1; /* request issued; not a confirmation of power-off */
}
int acpi_power_reset(void){if(!reset_ok)return 0;out8(reset_port,reset_value);return 1;}

int acpi_power_aml_available(void){return aml_ready;}
void acpi_power_bind_aml_io(const aml_region_io *io){aml_io=io;if(aml_ready)aml_bind_region_io(&aml,io);}
static int aml_sleep_method(const char name[4],unsigned state){
    if(!aml_ready)return 1;
    uint64_t arg=state;aml_value result;
    return aml_eval_optional_method(&aml,name,&arg,1,&result,0);
}
int acpi_power_sleep_type(unsigned state,unsigned *a,unsigned *b){
    if((state!=1&&state!=3)||!a||!b||!(sleep_mask&(1u<<state)))return 0;
    *a=types_a[state];*b=types_b[state];return 1;
}
int acpi_power_s1_available(void){return s1_config.control_a!=0;}
/* Caller must quiesce all devices, configure wake sources and serialize power
 * transitions. No shell or boot path invokes this hardware operation. */
static uint16_t pm_read(void *ctx,uint16_t p){(void)ctx;return in16(p);}
static void pm_write(void *ctx,uint16_t p,uint16_t v){(void)ctx;out16(p,v);}
static void pm_relax(void *ctx){(void)ctx;__asm__ volatile("pause");}
static volatile uint8_t *firmware_facs(unsigned *size){
    if(!facs_address||(facs_address&63))return 0;
    volatile uint8_t *header=memory_acpi_nvs(facs_address,64);
    if(!header||header[0]!='F'||header[1]!='A'||header[2]!='C'||header[3]!='S')return 0;
    *size=(uint32_t)header[4]|(uint32_t)header[5]<<8|
          (uint32_t)header[6]<<16|(uint32_t)header[7]<<24;
    return *size>=64?memory_acpi_nvs(facs_address,*size):0;
}
int acpi_power_s3_prepare(acpi_s3_transaction *t,acpi_resume_registry *devices,
                          void *page,size_t capacity,uint32_t physical,uint32_t cr3,
                          uint64_t stack,uint64_t entry){
    unsigned size;
    volatile uint8_t *facs=firmware_facs(&size);
    return facs&&acpi_s3_prepare(t,devices,facs,size,page,capacity,physical,cr3,stack,entry);
}
static void flush_bsp_caches(void *ctx){
    (void)ctx;
    __asm__ volatile("wbinvd":::"memory");
}
int acpi_power_s3_request(acpi_s3_transaction *t){
    unsigned size;
    uint64_t flags;
    __asm__ volatile("pushfq; popq %0":"=r"(flags));
    if(!t||(flags&(1u<<9))||!s3_config.control_a||!t->facs||
       t->facs!=firmware_facs(&size)||t->facs_size!=size)return 0;
    const acpi_pm_io io={0,pm_read,pm_write,pm_relax};
    return acpi_s3_request(t,&s3_config,&io,flush_bsp_caches);
}
int acpi_power_s1_enter(void){
    if(!acpi_power_s1_available()||!cpu_policy_begin())return 0;
    cpu_power_saved_policy saved;
    int have=cpu_power_policy_save(&saved);
    if(!aml_sleep_method("_PTS",1)){
        if(have)(void)cpu_power_policy_restore(&saved);
        (void)acpi_power_retry_cpu_policy();return 0;
    }
    const acpi_pm_io io={0,pm_read,pm_write,pm_relax};
    int ok=acpi_s1_cycle(&io,&s1_config,1000000u);
    if(ok)ok=aml_sleep_method("_WAK",1);
    int local_ok=!have||cpu_power_policy_restore(&saved);
    int platform_ok=acpi_power_retry_cpu_policy();
    return ok&&local_ok&&platform_ok;
}
typedef struct {const acpi_sleep_ops *ops;unsigned prepare_attempted;} aml_sleep_context;
static int aml_sleep_prepare(void *p,unsigned state){
    aml_sleep_context *c=p;char name[4]={'_','P','T','S'};
    if(!aml_sleep_method(name,state))return 0;
    c->prepare_attempted=1;return c->ops->prepare(c->ops->ctx,state);
}
static int aml_sleep_enter(void *p,unsigned state,unsigned a,unsigned b){
    aml_sleep_context *c=p;return c->ops->enter(c->ops->ctx,state,a,b);
}
static int aml_sleep_resume(void *p,unsigned state){
    aml_sleep_context *c=p;char name[4]={'_','W','A','K'};
    return aml_sleep_method(name,state)&&c->ops->resume(c->ops->ctx,state);
}
static void aml_sleep_rollback(void *p,unsigned state){
    aml_sleep_context *c=p;if(c->prepare_attempted)c->ops->rollback(c->ops->ctx,state);
}
int acpi_power_sleep(unsigned state,const acpi_sleep_ops *ops){
    unsigned a,b;if(!acpi_power_sleep_type(state,&a,&b))return ACPI_SLEEP_UNSUPPORTED;
    if(!ops||!ops->prepare||!ops->enter||!ops->resume||!ops->rollback)return ACPI_SLEEP_UNSUPPORTED;
    if(!cpu_policy_begin())return ACPI_SLEEP_FAILED;
    cpu_power_saved_policy saved;
    int have=cpu_power_policy_save(&saved);
    aml_sleep_context context={ops,0};
    const acpi_sleep_ops wrapped={&context,aml_sleep_prepare,aml_sleep_enter,aml_sleep_resume,aml_sleep_rollback};
    int result=acpi_sleep_transition(&wrapped,state,a,b);
    int local_ok=!have||cpu_power_policy_restore(&saved);
    int platform_ok=acpi_power_retry_cpu_policy();
    return local_ok&&platform_ok?result:ACPI_SLEEP_FAILED;
}

/* This narrow backend only accepts naturally aligned ACPI NVS registers.
 * All use is BSP-serialized; arbitrary memory or PCC descriptors are refused. */
static int cppc_nvs_read(void *ctx,uint64_t addr,unsigned bytes,uint64_t *out){
    (void)ctx;
    if(!out||!(bytes==1||bytes==2||bytes==4||bytes==8)||addr%bytes)return 0;
    volatile void *p=memory_acpi_nvs(addr,bytes);if(!p)return 0;
    switch(bytes){
        case 1:*out=*(volatile uint8_t *)p;break;
        case 2:*out=*(volatile uint16_t *)p;break;
        case 4:*out=*(volatile uint32_t *)p;break;
        default:*out=*(volatile uint64_t *)p;break;
    }
    return 1;
}
static int cppc_nvs_write(void *ctx,uint64_t addr,unsigned bytes,uint64_t value){
    (void)ctx;
    if(!(bytes==1||bytes==2||bytes==4||bytes==8)||addr%bytes)return 0;
    volatile void *p=memory_acpi_nvs(addr,bytes);if(!p)return 0;
    switch(bytes){
        case 1:*(volatile uint8_t *)p=(uint8_t)value;break;
        case 2:*(volatile uint16_t *)p=(uint16_t)value;break;
        case 4:*(volatile uint32_t *)p=(uint32_t)value;break;
        default:*(volatile uint64_t *)p=value;break;
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    return 1;
}
static int cppc_pcc_allowed(void *ctx,uint64_t addr,unsigned bytes){(void)ctx;return memory_acpi_nvs(addr,bytes)!=0;}
static uint64_t cppc_pcc_time(void *ctx){(void)ctx;return timer_monotonic_ticks()*UINT64_C(10000);}
static void cppc_pcc_relax(void *ctx){(void)ctx;__asm__ volatile("pause");}
int acpi_power_cppc_open(unsigned processor_id,acpi_cppc *out){
    if(!out)return 0;
    out->ready=0;
    if(!aml_ready)return 0;
    const aml_object *cpu=0;
    for(unsigned i=0;i<aml.count;i++){
        const aml_object *o=&aml.objects[i];
        if(o->method!=2||!o->processor||o->processor_id!=processor_id)continue;
        if(cpu)return 0;
        cpu=o;
    }
    if(!cpu||cpu->path.depth>=AML_MAX_DEPTH)return 0;
    char path[4*AML_MAX_DEPTH];
    for(unsigned i=0;i<cpu->path.depth;i++)for(unsigned j=0;j<4;j++)
        path[4*i+j]=(char)(cpu->path.seg[i]>>(8*j));
    unsigned n=4*cpu->path.depth;
    path[n]='_';path[n+1]='C';path[n+2]='P';path[n+3]='C';
    aml_value v;const acpi_cppc_io io={0,cppc_nvs_read,cppc_nvs_write};
    if(!aml_eval_path(&aml,path,cpu->path.depth+1,0,0,&v))return 0;
    unsigned found=0,id=0;
    for(unsigned i=0;i<v.count;i++)if(v.reg_mask&(1u<<i)){
        uint32_t meta=v.reg_meta[i];
        if((meta&255)==10){
            if(found&&id!=(meta>>24))return 0;
            found=1;id=meta>>24;
        }
    }
    if(!found)return acpi_cppc_open(out,&v,&io);
    /* Do not share channels with other clients or reopen a failed channel.
     * Both shared memory and doorbell must reside in authorized ACPI NVS. */
    if(cppc_pcc_claimed||!cppc_pcct)return 0;
    const acpi_pcc_io pio={0,cppc_nvs_read,cppc_nvs_write,cppc_pcc_time,cppc_pcc_relax};
    if(!acpi_pcc_open(&cppc_pcc_channel,cppc_pcct,cppc_pcct_size,id,&pio))return 0;
    if(cppc_pcc_channel.type>=4||!acpi_pcc_regions_allowed(&cppc_pcc_channel,cppc_pcc_allowed,0))return 0;
    cppc_pcc_claimed=1;
    return acpi_cppc_open_pcc(out,&v,&cppc_pcc_channel);
}
