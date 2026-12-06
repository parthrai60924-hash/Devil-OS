#include "wifi_sae_keys.h"
#include "wifi_sha256.h"
#include "wifi_crypto.h"
static void cp(uint8_t *d,const uint8_t *s,unsigned n){while(n--)*d++=*s++;}
int wifi_sae19_keys(const uint8_t *x,const uint8_t *sum,uint8_t *kck,uint8_t *pmk,uint8_t *id){
    if(!x||!sum||!kck||!pmk||!id)return 0;
    static const uint8_t label[]="SAE KCK and PMK";
    uint8_t zero[32],seed[32],keys[64];wifi_secure_zero(zero,32);
    wifi_hmac_sha256(zero,32,x,32,seed);
    int ok=wifi_kdf_sha256(seed,32,label,sizeof label-1,sum,32,keys,64);
    if(ok){cp(kck,keys,32);cp(pmk,keys+32,32);cp(id,sum,16);}
    wifi_secure_zero(seed,32);wifi_secure_zero(keys,64);return ok;
}
void wifi_sae19_confirm(const uint8_t *kck,uint16_t count,const uint8_t *first,const uint8_t *second,uint8_t *out){
    uint8_t buf[194];buf[0]=count;buf[1]=count>>8;cp(buf+2,first,96);cp(buf+98,second,96);
    wifi_hmac_sha256(kck,32,buf,sizeof buf,out);wifi_secure_zero(buf,sizeof buf);
}
int wifi_sae19_check_confirm(const uint8_t *kck,uint16_t count,const uint8_t *peer,const uint8_t *own,const uint8_t *received){
    if(!kck||!peer||!own||!received||!count)return 0;
    uint8_t result[32];wifi_sae19_confirm(kck,count,peer,own,result);
    unsigned diff=0;for(unsigned i=0;i<32;i++)diff|=result[i]^received[i];
    wifi_secure_zero(result,32);return !diff;
}
