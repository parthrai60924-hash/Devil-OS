#include "wifi_sae_h2e.h"
#include "wifi_p256.h"
#include "wifi_sha256.h"
#include "wifi_crypto.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static void expand48(const uint8_t seed[32],const uint8_t *label,size_t n,uint8_t out[48]){
    uint8_t msg[64],t[32];cp(msg,label,n);msg[n]=1;
    wifi_hmac_sha256(seed,32,msg,n+1,t);cp(out,t,32);
    cp(msg,t,32);cp(msg+32,label,n);msg[32+n]=2;
    wifi_hmac_sha256(seed,32,msg,33+n,t);cp(out+32,t,16);
    wifi_secure_zero(msg,sizeof msg);wifi_secure_zero(t,32);
}
int wifi_sae_h2e_pt(const uint8_t *ssid,size_t sn,const uint8_t *pw,size_t pn,uint8_t out[64]){
    if(!out)return 0;
    if(!ssid||!sn||sn>32||!pw||!pn||pn>63){wifi_secure_zero(out,64);return 0;}
    static const uint8_t l1[]="SAE Hash to Element u1 P1",l2[]="SAE Hash to Element u2 P2";
    uint8_t seed[32],v[48],a[64],b[64];int ok=0;
    wifi_hmac_sha256(ssid,sn,pw,pn,seed);
    expand48(seed,l1,sizeof l1-1,v);
    if(!wifi_p256_sswu(v,a))goto end;
    expand48(seed,l2,sizeof l2-1,v);
    if(!wifi_p256_sswu(v,b))goto end;
    ok=wifi_p256_add(a,b,out);
end:
    if(!ok)wifi_secure_zero(out,64);
    wifi_secure_zero(seed,32);wifi_secure_zero(v,48);wifi_secure_zero(a,64);wifi_secure_zero(b,64);return ok;
}
int wifi_sae_h2e_pwe(const uint8_t pt[64],const uint8_t own[6],const uint8_t peer[6],uint8_t out[64]){
    if(!out)return 0;
    if(!pt||!own||!peer||(own[0]&1)||(peer[0]&1)){wifi_secure_zero(out,64);return 0;}
    unsigned i=0;while(i<6&&own[i]==peer[i])i++;
    if(i==6){wifi_secure_zero(out,64);return 0;}
    const uint8_t *hi=own[i]>peer[i]?own:peer,*lo=hi==own?peer:own;
    uint8_t msg[12],salt[32],hash[32],scalar[32];cp(msg,hi,6);cp(msg+6,lo,6);
    wifi_secure_zero(salt,32);wifi_hmac_sha256(salt,32,msg,12,hash);
    int ok=wifi_p256_h2e_scalar(hash,scalar)&&wifi_p256_mul(scalar,pt,out);
    if(!ok)wifi_secure_zero(out,64);
    wifi_secure_zero(hash,32);wifi_secure_zero(scalar,32);return ok;
}
