#include <assert.h>
#include "ar9285.h"
typedef struct {uint16_t words[256];unsigned fail;} fixture;
static int read(void *p,unsigned i,uint16_t *out){fixture *f=p;if(i>=256||i==f->fail)return 0;*out=f->words[i];return 1;}
static void checksum(fixture *f){f->words[65]=0;uint16_t x=0;for(unsigned i=64;i<80;i++)x^=f->words[i];f->words[65]=x^0xffff;}
int main(void){
    unsigned rev=99;assert(ar9285_revision(0xc0200ffu,&rev)==0);
    assert(ar9285_revision(0x000c02ff,&rev)&&rev==2);
    assert(!ar9285_revision(0xffffffff,&rev));
    fixture f={.fail=999};ar9285_info info;
    f.words[0]=0xa55a;f.words[64]=32;f.words[66]=0xe001;f.words[67]=2;
    f.words[68]=0x60;f.words[70]=0x1102;f.words[71]=0x3322;f.words[72]=0x5544;f.words[73]=0x0101;
    checksum(&f);assert(ar9285_eeprom_read_info(read,&f,&info)&&info.mac[0]==2&&info.mac[5]==0x55&&info.regdomain[0]==0x60);
    f.words[75]^=1;assert(!ar9285_eeprom_read_info(read,&f,&info));f.words[75]^=1;
    f.fail=72;assert(!ar9285_eeprom_read_info(read,&f,&info));f.fail=999;
    f.words[70]|=1;checksum(&f);assert(!ar9285_eeprom_read_info(read,&f,&info));return 0;
}
