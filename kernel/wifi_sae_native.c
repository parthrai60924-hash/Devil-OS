#include "wifi_sae_native.h"
#include "wifi_sae_h2e.h"
#include "wifi_p256.h"
#include "wifi_p256_validate.h"
#include "wifi_sha256.h"
#include "wifi_crypto.h"
#include "random.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static void clear(void *v){wifi_secure_zero(v,sizeof(wifi_sae_native));}
static int pwe(uint8_t out[64],const uint8_t *pw,size_t n,const uint8_t *own,const uint8_t *peer){
    static const uint8_t prime[32]={0xff,0xff,0xff,0xff,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff};
    static const uint8_t label[]="SAE Hunting and Pecking";
    uint8_t mac[12],msg[64],seed[32],x[32],candidate[64];
    unsigned i=0;while(i<6&&own[i]==peer[i])i++;
    if(i==6||!n||n>63)return 0;
    const uint8_t *hi=own[i]>peer[i]?own:peer,*lo=hi==own?peer:own;
    cp(mac,hi,6);cp(mac+6,lo,6);cp(msg,pw,n);
    unsigned found=0;wifi_secure_zero(out,64);
    /* Fixed number of candidate attempts; fail closed if all fail. The
     * underlying field code still needs compiler/side-channel review. */
    for(unsigned j=1;j<=40;j++){
        msg[n]=(uint8_t)j;wifi_hmac_sha256(mac,12,msg,n+1,seed);
        wifi_kdf_sha256(seed,32,label,sizeof label-1,prime,32,x,32);
        unsigned ok=(unsigned)wifi_p256_from_x(x,seed[31]&1,candidate);
        uint8_t mask=(uint8_t)(0u-(ok&(found^1u)));
        for(unsigned k=0;k<64;k++)out[k]=(out[k]&~mask)|(candidate[k]&mask);
        found|=ok;
    }
    wifi_secure_zero(msg,sizeof msg);wifi_secure_zero(seed,32);wifi_secure_zero(x,32);wifi_secure_zero(candidate,64);
    return (int)found;
}
static int commit_native(wifi_sae_native *s,uint8_t out[96]){
    uint8_t mask[32],point[64];int ok=0;
    for(unsigned i=0;i<64;i++){
        if(!random_bytes(s->random,32)||!random_bytes(mask,32))goto end;
        if(!wifi_p256_commit_scalar_valid(s->random)||!wifi_p256_commit_scalar_valid(mask)||
           !wifi_p256_scalar_add(s->random,mask,s->scalar)||!wifi_p256_commit_scalar_valid(s->scalar))continue;
        if(!wifi_p256_mul(mask,s->pwe,point)||!wifi_p256_negate(point,out+32))goto end;
        cp(out,s->scalar,32);s->ready=1;ok=1;break;
    }
end:
    wifi_secure_zero(mask,32);wifi_secure_zero(point,64);
    if(!ok){clear(s);wifi_secure_zero(out,96);}return ok;
}
static int prepare(void *v,const uint8_t *pw,size_t n,const uint8_t own[6],const uint8_t peer[6],uint8_t out[96]){
    wifi_sae_native *s=v;clear(s);
    if(!pwe(s->pwe,pw,n,own,peer)){clear(s);return 0;}
    return commit_native(s,out);
}
static int prepare_pt(void *v,const uint8_t *pt,size_t n,const uint8_t own[6],const uint8_t peer[6],uint8_t out[96]){
    wifi_sae_native *s=v;clear(s);
    if(n!=64||!wifi_sae_h2e_pwe(pt,own,peer,s->pwe)){clear(s);return 0;}
    return commit_native(s,out);
}
static int derive(void *v,const uint8_t peer[96],uint8_t x[32],uint8_t sum[32]){
    wifi_sae_native *s=v;uint8_t t[64],u[64];int ok=0;
    if(s->ready&&wifi_sae19_commit_valid(peer)&&
       wifi_p256_mul(peer,s->pwe,t)&&wifi_p256_add(t,peer+32,u)&&
       wifi_p256_mul(s->random,u,t)&&wifi_p256_scalar_add(s->scalar,peer,sum)){
        cp(x,t,32);ok=1;
    }
    wifi_secure_zero(t,64);wifi_secure_zero(u,64);
    if(!ok){wifi_secure_zero(x,32);wifi_secure_zero(sum,32);}return ok;
}
static const wifi_sae_backend backend={prepare,derive,clear};
int wifi_sae_native_start(wifi_sae_session *s,wifi_sae_native *ctx,const uint8_t *pw,size_t n,const uint8_t *own,const uint8_t *peer){
    return wifi_sae_start(s,&backend,ctx,pw,n,own,peer);
}

static const wifi_sae_backend h2e_backend={prepare_pt,derive,clear};
int wifi_sae_native_h2e_start(wifi_sae_session *s,wifi_sae_native *ctx,const uint8_t *ssid,size_t sn,const uint8_t *pw,size_t pn,const uint8_t *own,const uint8_t *peer){
    if(!s||!ctx||s->state||s->backend)return 0;
    uint8_t pt[64];int ok=wifi_sae_h2e_pt(ssid,sn,pw,pn,pt)&&wifi_sae_start(s,&h2e_backend,ctx,pt,64,own,peer);
    wifi_secure_zero(pt,64);return ok;
}
