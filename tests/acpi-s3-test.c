#include "acpi_s3.h"
#include "aml.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static aml_namespace ns;
static unsigned long long get(const unsigned char *p,unsigned n){unsigned long long v=0;for(unsigned i=0;i<n;i++)v|=(unsigned long long)p[i]<<(8*i);return v;}
extern const unsigned char acpi_wake_start[],acpi_wake_seg[],acpi_wake_cr3[],acpi_wake_stack[],acpi_wake_entry[],acpi_wake_jump[],acpi_wake_long[],acpi_wake_gdtbase[],acpi_wake_gdt[];
#define OFF(x) ((size_t)((uintptr_t)(x)-(uintptr_t)acpi_wake_start))
int main(void){
    unsigned char f[64]={0},buf[4096];memcpy(f,"FACS",4);f[4]=64;f[12]=0x34;f[24]=0x56;f[32]=1;
    acpi_facs_saved saved={0};assert(!acpi_facs_arm(f,63,0x8000,&saved));assert(!acpi_facs_arm(f,64,0x8001,&saved));
    assert(acpi_facs_arm(f,64,0x8000,&saved));assert(get(f+12,4)==0x8000&&get(f+24,8)==0);assert(!acpi_facs_arm(f,64,0x9000,&saved));
    assert(acpi_facs_restore(f,64,&saved));assert(get(f+12,4)==0x34&&get(f+24,8)==0x56);
    f[32]=2;f[36]=0x81;
    assert(acpi_facs_arm(f,64,0x8000,&saved)&&f[36]==0x80);
    f[36]|=4;
    assert(acpi_facs_restore(f,64,&saved)&&f[36]==0x85);
    f[32]=1;
    assert(acpi_facs_arm(f,64,0x8000,&saved)&&f[36]==0x85);
    assert(acpi_facs_restore(f,64,&saved));
    size_t n=acpi_s3_build(buf,sizeof(buf),0x8000,0x100000,0xffff800000010000ull,0xffffffff80001000ull);
    assert(n>64&&n<4096);assert(get(buf+OFF(acpi_wake_seg),2)==0x800);assert(get(buf+OFF(acpi_wake_cr3),4)==0x100000);
    assert(get(buf+OFF(acpi_wake_jump),4)==0x8000+OFF(acpi_wake_long));assert(get(buf+OFF(acpi_wake_gdtbase),4)==0x8000+OFF(acpi_wake_gdt));
    assert(get(buf+OFF(acpi_wake_stack),8)==0xffff800000010000ull);assert(get(buf+OFF(acpi_wake_entry),8)==0xffffffff80001000ull);
    assert(!acpi_s3_build(buf,1,0x8000,0x100000,0x10000,0x1000));assert(!acpi_s3_build(buf,sizeof(buf),0x8000,0x100001,0x10000,0x1000));
    unsigned char loop[]={0x14,0x15,'L','O','O','P',0,0x70,0,0x60,0xa2,0x09,0x95,0x60,0x0a,3,0x72,0x60,1,0x60,0xa4,0x60};
    aml_value v;assert(aml_load(&ns,loop,sizeof(loop)));assert(aml_eval(&ns,"LOOP",0,0,&v)&&v.item[0]==3);
    unsigned char call[]={0x14,8,'I','N','C','0',1,0xa4,0x68,0x14,13,'C','A','L','L',0,0xa4,'I','N','C','0',0x0a,9};
    assert(aml_load(&ns,call,sizeof(call)));assert(aml_eval(&ns,"CALL",0,0,&v)&&v.item[0]==9);
    unsigned char branch[]={0x14,13,'T','E','S','T',1,0xa0,4,0x68,0xa4,1,0xa4,0};uint64_t arg=1;
    assert(aml_load(&ns,branch,sizeof(branch)));assert(aml_eval(&ns,"TEST",&arg,1,&v)&&v.item[0]==1);arg=0;assert(aml_eval(&ns,"TEST",&arg,1,&v)&&v.item[0]==0);
    unsigned char spin[]={0x14,10,'S','P','I','N',0,0xa2,3,1,0xa3};
    assert(aml_load(&ns,spin,sizeof(spin)));assert(!aml_eval(&ns,"SPIN",0,0,&v));
    puts("ACPI FACS, wake trampoline layout and bounded AML control flow passed (not hardware execution).");
}
