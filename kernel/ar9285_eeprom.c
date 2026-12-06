/* AR9285 4-kbit little-endian EEPROM identity reader.
 * Register/layout reference: Linux ath9k reg.h, eeprom.h, eeprom_4k.c.
 * Diagnostic only: never interpret calibration bytes as TX permission. */
#include "ar9285.h"
int ar9285_revision(uint32_t v,unsigned *revision){
    if(!revision||v==UINT32_MAX||(v&255)!=255||((v&0xfffc0000u)>>12)!=0xc0||(v&0x2000))return 0;
    unsigned r=(v>>8)&15;
    if(r>2)return 0;
    *revision=r;return 1;
}
int ar9285_eeprom_read_info(ar9285_read_word read,void *ctx,ar9285_info *out){
    if(!read||!out)return 0;
    uint16_t magic,length,word[192];
    /* Reject swapped EEPROM variants until explicitly implemented. */
    if(!read(ctx,0,&magic)||magic!=0xa55a||!read(ctx,64,&length)||
       length<32||length>384||(length&1))return 0;
    word[0]=length;uint16_t checksum=length;
    for(unsigned i=1;i<length/2;i++){
        if(!read(ctx,64+i,&word[i]))return 0;
        checksum^=word[i];
    }
    if(checksum!=0xffff||(word[2]>>12)!=0xe||!(word[2]&0xfff)||(word[3]&0x100)||
       !(word[3]&2)||word[9]!=0x0101)return 0;
    uint8_t mac[6];unsigned any=0;
    for(unsigned i=0;i<3;i++){mac[2*i]=(uint8_t)word[6+i];mac[2*i+1]=word[6+i]>>8;any|=mac[2*i]|mac[2*i+1];}
    if(!any||(mac[0]&1))return 0;
    for(unsigned i=0;i<6;i++)out->mac[i]=mac[i];
    out->version=word[2];out->regdomain[0]=word[4];out->regdomain[1]=word[5];out->rf_silent=word[10];
    return 1;
}
