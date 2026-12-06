#include <assert.h>
#include "ar9285.h"
static uint16_t w[192];
static int rd(void *ctx,unsigned addr,uint16_t *v){
    (void)ctx;if(addr==0){*v=0xa55a;return 1;}
    if(addr<64||addr>=256)return 0;
    *v=w[addr-64];return 1;
}
static void byte(unsigned n,unsigned v){
    unsigned s=(n&1)*8;w[n/2]=(uint16_t)((w[n/2]&~(255u<<s))|(v<<s));
}
static void checksum(void){
    w[1]=0;uint16_t s=0;for(unsigned i=0;i<w[0]/2;i++)s^=w[i];w[1]=s^0xffff;
}
int main(void){
    w[0]=376;w[2]=0xe001;w[3]=2;w[9]=0x0101;
    byte(267,0x12);byte(279,112);byte(280,0x40|30);
    byte(281,137);byte(282,20);byte(283,255);
    checksum();ar9285_ctl_table t;
    assert(ar9285_eeprom_read_ctl(rd,0,&t));
    assert(t.count==1&&t.entry[0].count==2&&t.entry[0].index==0x12);
    assert(t.entry[0].edge[0].power_half_dbm==30&&t.entry[0].edge[0].flags==1);
    byte(281,111);checksum();assert(!ar9285_eeprom_read_ctl(rd,0,&t)&&!t.count);
    byte(281,137);checksum();w[1]^=1;assert(!ar9285_eeprom_read_ctl(rd,0,&t));
    w[0]=374;checksum();assert(!ar9285_eeprom_read_ctl(rd,0,&t));
    return 0;
}
