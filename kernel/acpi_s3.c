#include "acpi_s3.h"
static uint64_t get(const volatile uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
static void set(volatile uint8_t *p,unsigned n,uint64_t v){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(8*i));}
static int facs(const volatile uint8_t *p,size_t n){return p&&n>=64&&p[0]=='F'&&p[1]=='A'&&p[2]=='C'&&p[3]=='S'&&get(p+4,4)>=64&&get(p+4,4)<=n;}
int acpi_facs_arm(volatile uint8_t *p,size_t n,uint32_t address,acpi_facs_saved *s){
    if(!s||s->armed||!facs(p,n)||address<0x1000||address>=0x100000||(address&15))return 0;
    s->legacy=(uint32_t)get(p+12,4);s->has_extended=p[32]>=1;s->extended=s->has_extended?get(p+24,8):0;
    s->has_ospm_flags=p[32]>=2;
    if(s->has_ospm_flags){
        s->wake64=p[36]&1u;
        p[36]&=(uint8_t)~1u; /* Request the real-mode entry used by our trampoline. */
    }
    if(s->has_extended)set(p+24,8,0);
    set(p+12,4,address);__atomic_thread_fence(__ATOMIC_SEQ_CST);s->armed=1;return 1;
}
int acpi_facs_restore(volatile uint8_t *p,size_t n,acpi_facs_saved *s){
    if(!s||!s->armed||!facs(p,n))return 0;
    set(p+12,4,s->legacy);if(s->has_extended)set(p+24,8,s->extended);
    if(s->has_ospm_flags)p[36]=(uint8_t)((p[36]&~1u)|s->wake64);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);s->armed=0;return 1;
}
extern const uint8_t acpi_wake_start[],acpi_wake_end[],acpi_wake_seg[],acpi_wake_gdtbase[],acpi_wake_gdt[],acpi_wake_jump[],acpi_wake_long[],acpi_wake_cr3[],acpi_wake_stack[],acpi_wake_entry[];
#define OFF(x) ((size_t)((uintptr_t)(x)-(uintptr_t)acpi_wake_start))
size_t acpi_s3_build(void *out,size_t cap,uint32_t physical,uint32_t cr3,uint64_t stack,uint64_t entry){
    size_t n=OFF(acpi_wake_end);
    if(!out||!n||n>cap||physical<0x1000||(physical&15)||physical>=0x100000||n>0x100000-physical||!cr3||(cr3&4095)||!stack||(stack&15)||!entry)return 0;
    /* Reject noncanonical 48-bit virtual addresses. */
    if((stack>>47)!=0&&(stack>>47)!=0x1ffff)return 0;
    if((entry>>47)!=0&&(entry>>47)!=0x1ffff)return 0;
    uint8_t *p=out;for(size_t i=0;i<n;i++)p[i]=acpi_wake_start[i];
    set(p+OFF(acpi_wake_seg),2,physical>>4);
    set(p+OFF(acpi_wake_gdtbase),4,physical+OFF(acpi_wake_gdt));
    set(p+OFF(acpi_wake_jump),4,physical+OFF(acpi_wake_long));
    set(p+OFF(acpi_wake_cr3),4,cr3);
    set(p+OFF(acpi_wake_stack),8,stack);set(p+OFF(acpi_wake_entry),8,entry);
    return n;
}
