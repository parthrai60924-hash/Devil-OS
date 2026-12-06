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

/* Packed ath9k 4K layout: base 32, customer 20, modal 68,
 * piers 3+60, targets 15+15+27+27, indices 12, edges 96. */
enum { CTL_INDEX_OFFSET=267, CTL_DATA_OFFSET=279, CTL_END=375 };
static unsigned eep_byte(const uint16_t *w,unsigned n){
    return (w[n/2]>>((n&1)*8))&255u;
}
int ar9285_eeprom_read_ctl(ar9285_read_word read,void *ctx,ar9285_ctl_table *out){
    if(!read||!out)return 0;
    *out=(ar9285_ctl_table){0};
    uint16_t magic,len,w[192];
    if(!read(ctx,0,&magic)||magic!=0xa55a||!read(ctx,64,&len)||
       len<CTL_END||len>sizeof(w)||(len&1))return 0;
    w[0]=len;uint16_t sum=len;
    for(unsigned i=1;i<len/2;i++){
        if(!read(ctx,64+i,&w[i]))return 0;
        sum^=w[i];
    }
    if(sum!=0xffff||(w[2]>>12)!=0xe||!(w[2]&0xfff)||
       (w[3]&0x100)||!(w[3]&2)||w[9]!=0x0101)return 0;
    ar9285_ctl_table t={0};
    for(unsigned i=0;i<AR9285_CTL_COUNT;i++){
        unsigned idx=eep_byte(w,CTL_INDEX_OFFSET+i);
        if(!idx)break;
        if(idx==255)return 0;
        ar9285_ctl_entry *e=&t.entry[t.count];
        e->index=(uint8_t)idx;
        unsigned prev=0;
        for(unsigned j=0;j<AR9285_CTL_EDGES;j++){
            unsigned off=CTL_DATA_OFFSET+8*i+2*j;
            unsigned f=eep_byte(w,off),v=eep_byte(w,off+1);
            if(f==255)break;
            if(!f||f<=prev)return 0;
            e->edge[e->count++]=(ar9285_ctl_edge){(uint8_t)f,(uint8_t)(v&63),(uint8_t)(v>>6)};
            prev=f;
        }
        if(!e->count)return 0;
        t.count++;
    }
    if(!t.count)return 0;
    *out=t;return 1;
}
