#include <assert.h>
#include "ar9285_init.h"
const ar9285_info *ar9285_get_info(void){return 0;}
int ar9285_get_subsystem(uint32_t *v){(void)v;return 0;}
static int attest(void *p,const ar9285_info *b,uint64_t a,const ar9285_transport *t){(void)p;(void)b;(void)a;(void)t;return 0;}
static int setup(void *p,const ar9285_info *b,const ar9285_tables *t,unsigned c){(void)p;(void)b;(void)t;(void)c;return 0;}
static int verify(void *p,unsigned c,int l){(void)p;(void)c;(void)l;return 0;}
int main(void){
    ar9285_info b={.mac={2,1,2,3,4,5},.revision=2,.version=0xe003,.regdomain={1,2}};
    ar9285_board_entry e[2]={{.subsystem=0x1234168c,.revision=2,.eeprom_version=0xe003,
        .profile={.mac={2,1,2,3,4,5},.policy={.regdomain={1,2}},.attest=attest,.board_setup=setup,.verify=verify}}};
    assert(ar9285_board_select(e,1,0x1234168c,&b)==&e[0].profile);
    assert(!ar9285_board_select(e,1,0x1235168c,&b));
    b.mac[5]=6;assert(!ar9285_board_select(e,1,0x1234168c,&b));b.mac[5]=5;
    e[1]=e[0];assert(!ar9285_board_select(e,2,0x1234168c,&b));
    e[0].profile.verify=0;assert(!ar9285_board_select(e,1,0x1234168c,&b));
    assert(!ar9285_platform_profile_get());
    return 0;
}
