#include <assert.h>
#include <string.h>
#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/obj_mac.h>
#include "wifi_p256.h"
#include "wifi_p256_validate.h"
static void encoded(const EC_GROUP *g,const EC_POINT *p,BN_CTX *ctx,uint8_t out[64]){
    uint8_t buf[65];assert(EC_POINT_point2oct(g,p,POINT_CONVERSION_UNCOMPRESSED,buf,65,ctx)==65);memcpy(out,buf+1,64);
}
int main(void){
    EC_GROUP *g=EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1);BN_CTX *ctx=BN_CTX_new();
    BIGNUM *n=BN_new(),*k=BN_new();EC_POINT *p=EC_POINT_new(g),*q=EC_POINT_new(g);
    assert(g&&ctx&&n&&k&&p&&q&&EC_GROUP_get_order(g,n,ctx));
    uint8_t gen[64],a[64],b[64],expected[64],scalar[32]={0},order[32],s[32]={0};
    encoded(g,EC_GROUP_get0_generator(g),ctx,gen);assert(wifi_p256_from_x(gen,gen[63]&1,a)&&!memcmp(a,gen,64));
    assert(wifi_p256_negate(gen,b)&&wifi_p256_from_x(gen,(gen[63]&1)^1,a)&&!memcmp(a,b,64));
    assert(!wifi_p256_add(gen,b,a));for(unsigned i=0;i<64;i++)assert(!a[i]);
    scalar[31]=1;assert(wifi_p256_mul(scalar,gen,a)&&!memcmp(a,gen,64));
    scalar[31]=2;assert(wifi_p256_mul(scalar,gen,a)&&wifi_p256_add(gen,gen,b)&&!memcmp(a,b,64));
    assert(BN_set_word(k,2)&&EC_POINT_mul(g,p,k,0,0,ctx));encoded(g,p,ctx,expected);assert(!memcmp(a,expected,64));
    /* Arbitrary non-generator base and random scalar, independent OpenSSL result. */
    for(unsigned i=0;i<3;i++){
        do{assert(BN_priv_rand_range(k,n));}while(BN_is_zero(k));
        assert(BN_bn2binpad(k,scalar,32)==32&&EC_POINT_mul(g,q,0,p,k,ctx));
        encoded(g,q,ctx,expected);assert(wifi_p256_mul(scalar,b,a)&&!memcmp(a,expected,64));
    }
    assert(BN_bn2binpad(n,order,32)==32&&!wifi_p256_scalar_valid(order)&&!wifi_p256_mul(order,gen,a));
    assert(BN_sub_word(n,1)&&BN_bn2binpad(n,scalar,32)==32);s[31]=1;
    assert(wifi_p256_scalar_add(scalar,s,order));for(unsigned i=0;i<32;i++)assert(!order[i]);
    assert(wifi_p256_mul(scalar,gen,a)&&wifi_p256_negate(gen,b)&&!memcmp(a,b,64));
    memset(scalar,0,32);assert(!wifi_p256_mul(scalar,gen,a));
    memset(gen,255,64);assert(!wifi_p256_from_x(gen,0,a)&&!wifi_p256_add(gen,b,a));
    EC_POINT_free(p);EC_POINT_free(q);BN_free(k);BN_free(n);BN_CTX_free(ctx);EC_GROUP_free(g);return 0;
}
