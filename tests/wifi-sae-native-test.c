/* Host-only interoperability groundwork: OpenSSL P-256 reference provider.
 * Legacy hunting-and-pecking for synthetic passwords only. Variable-time
 * candidate selection is deliberately NOT a production implementation.
 * This test cannot establish H2E support or real AP compatibility. */
#include <assert.h>
#include <string.h>
#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/obj_mac.h>
#include "wifi_sae_session.h"
#include "wifi_sha256.h"
#include "wifi_crypto.h"
#include "wifi_sae_native.h"
#include <openssl/rand.h>
/* Test-only entropy injection; the kernel uses random.c, not libcrypto. */
static int deny_entropy;
int random_bytes(void *p,size_t n){if(deny_entropy){memset(p,0,n);return 0;}return RAND_bytes(p,(int)n)==1;}
typedef struct {EC_GROUP *g;EC_POINT *pwe;BIGNUM *r,*order;BN_CTX *bn;} host_ctx;
static void clear(void *v){
    host_ctx *s=v;EC_POINT_clear_free(s->pwe);EC_GROUP_free(s->g);BN_clear_free(s->r);BN_free(s->order);BN_CTX_free(s->bn);
    memset(s,0,sizeof *s);
}
static int encode(host_ctx *s,const EC_POINT *p,uint8_t out[64]){
    uint8_t b[65];int ok=EC_POINT_point2oct(s->g,p,POINT_CONVERSION_UNCOMPRESSED,b,sizeof b,s->bn)==65;
    if(ok)memcpy(out,b+1,64);wifi_secure_zero(b,sizeof b);return ok;
}
static int prepare(void *v,const uint8_t *pw,size_t n,const uint8_t own[6],const uint8_t peer[6],uint8_t out[96]){
    host_ctx *s=v;int ok=0;
    s->g=EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1);s->bn=BN_CTX_new();
    s->r=BN_secure_new();s->order=BN_new();
    if(!s->g||!s->bn||!s->r||!s->order)return 0;
    s->pwe=EC_POINT_new(s->g);EC_POINT *el=EC_POINT_new(s->g);
    BIGNUM *p=BN_new(),*x=BN_new(),*mask=BN_secure_new(),*scalar=BN_secure_new();
    uint8_t macs[12],input[64],seed[32],candidate[32],prime[32];
    const uint8_t *hi=memcmp(own,peer,6)>0?own:peer,*lo=hi==own?peer:own;
    memcpy(macs,hi,6);memcpy(macs+6,lo,6);memcpy(input,pw,n);
    static const uint8_t label[]="SAE Hunting and Pecking";
    if(!s->pwe||!el||!p||!x||!mask||!scalar||!EC_GROUP_get_order(s->g,s->order,s->bn)||
       !EC_GROUP_get_curve(s->g,p,0,0,s->bn)||BN_bn2binpad(p,prime,32)!=32)goto end;
    for(unsigned i=1;i<=200;i++){
        input[n]=(uint8_t)i;wifi_hmac_sha256(macs,12,input,n+1,seed);
        if(!wifi_kdf_sha256(seed,32,label,sizeof label-1,prime,32,candidate,32)||!BN_bin2bn(candidate,32,x))goto end;
        if(BN_cmp(x,p)>=0)continue;
        if(EC_POINT_set_compressed_coordinates(s->g,s->pwe,x,seed[31]&1,s->bn)==1){ok=1;break;}
    }
    if(!ok)goto end;ok=0;
    BN_set_flags(s->r,BN_FLG_CONSTTIME);BN_set_flags(mask,BN_FLG_CONSTTIME);
    for(unsigned i=0;i<100;i++){
        if(!BN_priv_rand_range(s->r,s->order)||!BN_priv_rand_range(mask,s->order)||
           !BN_mod_add(scalar,s->r,mask,s->order,s->bn))goto end;
        if(BN_is_zero(s->r)||BN_is_one(s->r)||BN_is_zero(mask)||BN_is_one(mask)||BN_is_zero(scalar)||BN_is_one(scalar))continue;
        ok=BN_bn2binpad(scalar,out,32)==32&&EC_POINT_mul(s->g,el,0,s->pwe,mask,s->bn)&&
           EC_POINT_invert(s->g,el,s->bn)&&encode(s,el,out+32);break;
    }
end:
    EC_POINT_clear_free(el);BN_free(p);BN_clear_free(x);BN_clear_free(mask);BN_clear_free(scalar);
    wifi_secure_zero(input,sizeof input);wifi_secure_zero(seed,32);wifi_secure_zero(candidate,32);return ok;
}
static int derive(void *v,const uint8_t peer[96],uint8_t x[32],uint8_t sum[32]){
    /* Save own scalar for sum calculation in wrapper below. */
    host_ctx *s=v;
    BIGNUM *ps=BN_bin2bn(peer,32,0),*px=BN_bin2bn(peer+32,32,0),*py=BN_bin2bn(peer+64,32,0);
    EC_POINT *e=EC_POINT_new(s->g),*k=EC_POINT_new(s->g);
    int ok=ps&&px&&py&&e&&k&&EC_POINT_set_affine_coordinates(s->g,e,px,py,s->bn)&&
        EC_POINT_mul(s->g,k,0,s->pwe,ps,s->bn)&&EC_POINT_add(s->g,k,k,e,s->bn)&&
        !EC_POINT_is_at_infinity(s->g,k)&&EC_POINT_mul(s->g,k,0,k,s->r,s->bn)&&
        !EC_POINT_is_at_infinity(s->g,k)&&EC_POINT_get_affine_coordinates(s->g,k,px,0,s->bn)&&BN_bn2binpad(px,x,32)==32;
    (void)sum;
    BN_free(ps);BN_clear_free(px);BN_free(py);EC_POINT_clear_free(e);EC_POINT_clear_free(k);return ok;
}
typedef struct {host_ctx base;uint8_t scalar[32];} provider;
static void pclear(void *v){provider *p=v;clear(&p->base);wifi_secure_zero(p->scalar,32);}
static int pprepare(void *v,const uint8_t *pw,size_t n,const uint8_t own[6],const uint8_t peer[6],uint8_t out[96]){
    provider *p=v;if(!prepare(&p->base,pw,n,own,peer,out))return 0;memcpy(p->scalar,out,32);return 1;
}
static int pderive(void *v,const uint8_t peer[96],uint8_t x[32],uint8_t sum[32]){
    provider *p=v;host_ctx *s=&p->base;
    BIGNUM *a=BN_bin2bn(p->scalar,32,0),*b=BN_bin2bn(peer,32,0);
    int ok=a&&b&&derive(s,peer,x,sum)&&BN_mod_add(a,a,b,s->order,s->bn)&&BN_bn2binpad(a,sum,32)==32;
    BN_clear_free(a);BN_free(b);return ok;
}
static const wifi_sae_backend backend={pprepare,pderive,pclear};
static void exchange(int wrong){
    wifi_sae_session a={0},b={0};wifi_sae_native pa={0};provider pb={0};
    const uint8_t ma[]={2,0,0,0,0,1},mb[]={2,0,0,0,0,2};
    const uint8_t *password=(const uint8_t *)"test-password",*other=(const uint8_t *)(wrong?"different-password":"test-password");
    uint8_t ca[98],cb[98],fa[34],fb[34],ka[32],kb[32],ia[16],ib[16];
    assert(wifi_sae_native_start(&a,&pa,password,13,ma,mb));
    assert(wifi_sae_start(&b,&backend,&pb,other,strlen((const char *)other),mb,ma));
    assert(!wifi_sae_export(&a,ka,ia));
    assert(wifi_sae_commit(&a,ca,98)==98&&wifi_sae_commit(&b,cb,98)==98);
    assert(!wifi_sae_receive_commit(&a,ca,98));
    assert(wifi_sae_receive_commit(&a,cb,98)&&wifi_sae_receive_commit(&b,ca,98));
    assert(wifi_sae_confirm(&a,fa,34)==34&&wifi_sae_confirm(&b,fb,34)==34);
    if(wrong){
        assert(!wifi_sae_receive_confirm(&a,fb,34)&&!wifi_sae_export(&a,ka,ia));
        assert(!wifi_sae_receive_confirm(&b,fa,34)&&!wifi_sae_export(&b,kb,ib));
    }else{
        assert(wifi_sae_receive_confirm(&a,fb,34)&&wifi_sae_receive_confirm(&b,fa,34));
        assert(wifi_sae_export(&a,ka,ia)&&wifi_sae_export(&b,kb,ib));
        assert(!memcmp(ka,kb,32)&&!memcmp(ia,ib,16)&&!wifi_sae_export(&a,ka,ia));
    }
    wifi_sae_abort(&a);wifi_sae_abort(&b);
}
int main(void){exchange(0);exchange(1);wifi_sae_session s={0};wifi_sae_native c={0};const uint8_t a[]={2,0,0,0,0,1},b[]={2,0,0,0,0,2};deny_entropy=1;assert(!wifi_sae_native_start(&s,&c,(const uint8_t *)"test-password",13,a,b)&&!s.state&&!c.ready);for(unsigned i=0;i<sizeof c;i++)assert(!((const uint8_t *)&c)[i]);return 0;}
