#include "wifi_p256_validate.h"
typedef struct {uint32_t v[8];} u256;
static const u256 prime={{0xffffffff,0xffffffff,0xffffffff,0,0,0,1,0xffffffff}};
static const u256 order={{0xfc632551,0xf3b9cac2,0xa7179e84,0xbce6faad,0xffffffff,0xffffffff,0,0xffffffff}};
static const u256 curve_b={{0x27d2604b,0x3bce3c3e,0xcc53b0f6,0x651d06b0,0x769886bc,0xb3ebbd55,0xaa3a93e7,0x5ac635d8}};
static void decode(u256 *x,const uint8_t *p){
    for(unsigned i=0;i<8;i++){unsigned j=28-4*i;x->v[i]=(uint32_t)p[j]<<24|(uint32_t)p[j+1]<<16|(uint32_t)p[j+2]<<8|p[j+3];}
}
static int cmp(const u256 *a,const u256 *b){
    for(int i=7;i>=0;i--)if(a->v[i]!=b->v[i])return a->v[i]>b->v[i]?1:-1;
    return 0;
}
static void sub(u256 *r,const u256 *a,const u256 *b){
    uint64_t borrow=0;
    for(unsigned i=0;i<8;i++){uint64_t t=(uint64_t)b->v[i]+borrow;uint64_t av=a->v[i];r->v[i]=(uint32_t)(av-t);borrow=av<t;}
}
static void addmod(u256 *r,const u256 *a,const u256 *b){
    /* a+b mod p, avoiding overflow using p-b. All inputs public. */
    u256 limit;sub(&limit,&prime,b);
    if(cmp(a,&limit)>=0){sub(r,a,&limit);return;}
    uint64_t carry=0;
    for(unsigned i=0;i<8;i++){uint64_t t=(uint64_t)a->v[i]+b->v[i]+carry;r->v[i]=(uint32_t)t;carry=t>>32;}
}
static void submod(u256 *r,const u256 *a,const u256 *b){
    if(cmp(a,b)>=0){sub(r,a,b);return;}
    u256 d;sub(&d,b,a);sub(r,&prime,&d);
}
static void mulmod(u256 *out,const u256 *a,const u256 *b){
    u256 r={{0}},x=*a;
    for(unsigned i=0;i<256;i++){
        if((b->v[i/32]>>(i%32))&1)addmod(&r,&r,&x);
        addmod(&x,&x,&x);
    }
    *out=r;
}
int wifi_p256_public_point_valid(const uint8_t xy[64]){
    if(!xy)return 0;
    u256 x,y,t,r,l;
    decode(&x,xy);decode(&y,xy+32);
    if(cmp(&x,&prime)>=0||cmp(&y,&prime)>=0)return 0;
    mulmod(&l,&y,&y);mulmod(&t,&x,&x);mulmod(&r,&t,&x);
    submod(&r,&r,&x);submod(&r,&r,&x);submod(&r,&r,&x);
    addmod(&r,&r,&curve_b);return cmp(&r,&l)==0;
}
int wifi_p256_commit_scalar_valid(const uint8_t scalar[32]){
    if(!scalar)return 0;
    u256 s,one={{1}};decode(&s,scalar);
    return cmp(&s,&one)>0&&cmp(&s,&order)<0;
}
int wifi_sae19_commit_valid(const uint8_t commit[96]){
    return commit&&wifi_p256_commit_scalar_valid(commit)&&wifi_p256_public_point_valid(commit+32);
}
