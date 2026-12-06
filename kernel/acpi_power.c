#include "acpi_power.h"
#include "timer.h"
static uint16_t pm1a,pm1b,reset_port;
static uint8_t reset_value;
static unsigned sleep_a,sleep_b;
static int s5,reset_ok;
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const uint8_t *p){return le32(p)|(uint64_t)le32(p+4)<<32;}
static uint16_t gas_io(const uint8_t *p,unsigned width){
    uint64_t address=le64(p+4);
    if(p[0]!=1||p[1]!=width||p[2]|| (p[3]&&p[3]!=(width==8?1:2)) || !address || address>0xffffu-(width/8-1))return 0;
    return (uint16_t)address;
}
static uint16_t in16(uint16_t port){uint16_t v;__asm__ volatile("inw %w1,%0":"=a"(v):"Nd"(port));return v;}
static void out16(uint16_t port,uint16_t v){__asm__ volatile("outw %0,%w1"::"a"(v),"Nd"(port):"memory");}
static void out8(uint16_t port,uint8_t v){__asm__ volatile("outb %0,%w1"::"a"(v),"Nd"(port):"memory");}
void acpi_power_configure(const uint8_t *f,size_t n,const uint8_t *d,size_t dn){
    pm1a=pm1b=reset_port=0;s5=reset_ok=0;
    if(!f||n<116)return;
    unsigned flags=le32(f+112);
    if(n>=129&&(flags&(1u<<10))){
        reset_port=gas_io(f+116,8);reset_value=f[128];reset_ok=reset_port!=0;
    }
    if((flags&(1u<<20))||!d||dn<=36||f[89]!=2)return;
    uint32_t a=le32(f+64),b=le32(f+68);
    if(n>=196&&le64(f+176))pm1a=gas_io(f+172,16);
    else if(a&&a<=0xfffe)pm1a=(uint16_t)a;
    if(n>=196&&le64(f+188)) {pm1b=gas_io(f+184,16);if(!pm1b)return;}
    else if(b){if(b>0xfffe)return;pm1b=(uint16_t)b;}
    if(!pm1a||!acpi_static_s5(d+36,dn-36,&sleep_a,&sleep_b))return;
    s5=1;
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
