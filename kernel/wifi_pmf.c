#include "wifi_pmf.h"
#include "wifi_aes.h"
#include "wifi_crypto.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static unsigned same(const uint8_t *a,const uint8_t *b,unsigned n){unsigned v=0;while(n--)v|=*a++^*b++;return !v;}
void wifi_bip_clear(wifi_bip *s){if(s)wifi_secure_zero(s,sizeof *s);}
int wifi_bip_install(wifi_bip *s,const uint8_t *key,unsigned id,uint64_t pn){
    if(!s||!key||(id!=4&&id!=5)||pn>UINT64_C(0xffffffffffff))return 0;
    if(s->valid&&same(s->key,key,16))return 0;
    wifi_bip_clear(s);cp(s->key,key,16);s->keyid=id;s->ipn=pn;s->valid=1;return 1;
}
int wifi_bip_verify(wifi_bip *s,const uint8_t *p,size_t n,const uint8_t ap[6]){
    /* Deliberately limit to group disassociation/deauthentication. */
    if(!s||!s->valid||!p||!ap||n!=44||((p[0]!=0xa0)&&(p[0]!=0xc0))||
       (p[1]&0xc7)||!(p[4]&1)||!same(p+10,ap,6)||!same(p+16,ap,6)||(p[22]&15))return 0;
    const uint8_t *mmie=p+n-18;
    if(mmie[0]!=76||mmie[1]!=16||(mmie[2]|(unsigned)mmie[3]<<8)!=s->keyid)return 0;
    uint64_t pn=0;for(unsigned i=0;i<6;i++)pn|=(uint64_t)mmie[4+i]<<(8*i);
    if(pn<=s->ipn)return 0;
    uint8_t aad_body[40],tag[16];aad_body[0]=p[0];aad_body[1]=p[1]&0xc7;
    cp(aad_body+2,p+4,18);cp(aad_body+20,p+24,20);wifi_secure_zero(aad_body+32,8);
    int ok=wifi_aes_cmac(s->key,aad_body,sizeof aad_body,tag)&&same(tag,mmie+10,8);
    wifi_secure_zero(tag,16);wifi_secure_zero(aad_body,sizeof aad_body);
    if(ok)s->ipn=pn;
    return ok;
}
