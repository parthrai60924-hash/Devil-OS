#include "wifi_p256.h"
#include "wifi_crypto.h"
typedef struct {uint32_t v[8];} num;
typedef struct {num x,y,z;} jac;
static const num p={{0xffffffffu,0xffffffffu,0xffffffffu,0x00000000u,0x00000000u,0x00000000u,0x00000001u,0xffffffffu}};
static const num order={{0xfc632551u,0xf3b9cac2u,0xa7179e84u,0xbce6faadu,0xffffffffu,0xffffffffu,0,0xffffffffu}};
static const num b={{0x27d2604bu,0x3bce3c3eu,0xcc53b0f6u,0x651d06b0u,0x769886bcu,0xb3ebbd55u,0xaa3a93e7u,0x5ac635d8u}};
static const num inv_exp={{0xfffffffdu,0xffffffffu,0xffffffffu,0x00000000u,0x00000000u,0x00000000u,0x00000001u,0xffffffffu}},sqrt_exp={{0x00000000u,0x00000000u,0x40000000u,0x00000000u,0x00000000u,0x40000000u,0xc0000000u,0x3fffffffu}};
static const num zero={{0}},one={{1}};
static void copy(num *d,const num *s){for(unsigned i=0;i<8;i++)d->v[i]=s->v[i];}
static void decode(num *r,const uint8_t *s){for(unsigned i=0;i<8;i++){unsigned j=28-4*i;r->v[i]=(uint32_t)s[j]<<24|(uint32_t)s[j+1]<<16|(uint32_t)s[j+2]<<8|s[j+3];}}
static void encode(uint8_t *d,const num *a){for(unsigned i=0;i<32;i++)d[i]=(uint8_t)(a->v[7-i/4]>>(24-8*(i%4)));}
static unsigned iszero(const num *a){uint32_t v=0;for(unsigned i=0;i<8;i++)v|=a->v[i];return 1u^((v|(0u-v))>>31);}
static unsigned equal(const num *a,const num *b0){uint32_t v=0;for(unsigned i=0;i<8;i++)v|=a->v[i]^b0->v[i];return 1u^((v|(0u-v))>>31);}
static unsigned rawsub(num *r,const num *a,const num *b0){uint64_t borrow=0;for(unsigned i=0;i<8;i++){uint64_t t=(uint64_t)a->v[i]-b0->v[i]-borrow;r->v[i]=(uint32_t)t;borrow=t>>63;}return (unsigned)borrow;}
static unsigned rawadd(num *r,const num *a,const num *b0){uint64_t c=0;for(unsigned i=0;i<8;i++){uint64_t t=(uint64_t)a->v[i]+b0->v[i]+c;r->v[i]=(uint32_t)t;c=t>>32;}return (unsigned)c;}
static void selectn(num *r,const num *a,const num *b0,unsigned flag){uint32_t mask=0u-(uint32_t)flag;for(unsigned i=0;i<8;i++)r->v[i]=(a->v[i]&~mask)|(b0->v[i]&mask);}
static unsigned below(const num *a,const num *m){num t;unsigned c=rawsub(&t,a,m);wifi_secure_zero(&t,sizeof t);return c;}
static void addm(num *r,const num *a,const num *b0,const num *m){num t,u;unsigned c=rawadd(&t,a,b0);unsigned borrow=rawsub(&u,&t,m);selectn(r,&t,&u,c|(borrow^1u));wifi_secure_zero(&t,sizeof t);wifi_secure_zero(&u,sizeof u);}
static void add(num *r,const num *a,const num *b0){addm(r,a,b0,&p);}
static void sub(num *r,const num *a,const num *b0){num t,u;unsigned borrow=rawsub(&t,a,b0);(void)rawadd(&u,&t,&p);selectn(r,&t,&u,borrow);wifi_secure_zero(&t,sizeof t);wifi_secure_zero(&u,sizeof u);}
static unsigned bit(const num *a,unsigned i){return (a->v[i/32]>>(i%32))&1;}
static void mul(num *r,const num *a,const num *b0){
    num acc,x,t;copy(&acc,&zero);copy(&x,a);
    for(unsigned i=0;i<256;i++){add(&t,&acc,&x);selectn(&acc,&acc,&t,bit(b0,i));add(&x,&x,&x);}
    copy(r,&acc);wifi_secure_zero(&acc,sizeof acc);wifi_secure_zero(&x,sizeof x);wifi_secure_zero(&t,sizeof t);
}
static void sq(num *r,const num *a){mul(r,a,a);}
static void power(num *r,const num *a,const num *e){
    num t,u;copy(&t,&one);
    for(unsigned i=256;i>0;i--){sq(&t,&t);mul(&u,&t,a);selectn(&t,&t,&u,bit(e,i-1));}
    copy(r,&t);wifi_secure_zero(&t,sizeof t);wifi_secure_zero(&u,sizeof u);
}
static void rhs(num *r,const num *x){num t; sq(&t,x);mul(r,&t,x);sub(r,r,x);sub(r,r,x);sub(r,r,x);add(r,r,&b);wifi_secure_zero(&t,sizeof t);}
static void jcopy(jac *r,const jac *a){copy(&r->x,&a->x);copy(&r->y,&a->y);copy(&r->z,&a->z);}
static void jselect(jac *r,const jac *a,const jac *b0,unsigned v){selectn(&r->x,&a->x,&b0->x,v);selectn(&r->y,&a->y,&b0->y,v);selectn(&r->z,&a->z,&b0->z,v);}
static void inf(jac *r){copy(&r->x,&zero);copy(&r->y,&one);copy(&r->z,&zero);}
static int load(jac *r,const uint8_t *in){
    num l,t;decode(&r->x,in);decode(&r->y,in+32);copy(&r->z,&one);
    if(!below(&r->x,&p)||!below(&r->y,&p))return 0;
    sq(&l,&r->y);rhs(&t,&r->x);unsigned ok=equal(&l,&t);
    wifi_secure_zero(&l,sizeof l);wifi_secure_zero(&t,sizeof t);return (int)ok;
}
static int store(uint8_t *out,const jac *a){
    num i,i2,x,y;unsigned ok=iszero(&a->z)^1u;
    power(&i,&a->z,&inv_exp);sq(&i2,&i);mul(&x,&a->x,&i2);
    mul(&i2,&i2,&i);mul(&y,&a->y,&i2);
    encode(out,&x);encode(out+32,&y);
    uint8_t mask=(uint8_t)(0u-ok);for(unsigned j=0;j<64;j++)out[j]&=mask;
    wifi_secure_zero(&i,sizeof i);wifi_secure_zero(&i2,sizeof i2);wifi_secure_zero(&x,sizeof x);wifi_secure_zero(&y,sizeof y);return (int)ok;
}
/* Jacobian doubling, a=-3. No division or secret-dependent table indices. */
static void twice(jac *out,const jac *a){
    struct {num d,g,h,al,t,u; jac r;} s;
    sq(&s.d,&a->z);sq(&s.g,&a->y);mul(&s.h,&a->x,&s.g);
    sub(&s.t,&a->x,&s.d);add(&s.u,&a->x,&s.d);mul(&s.al,&s.t,&s.u);
    add(&s.t,&s.al,&s.al);add(&s.al,&s.t,&s.al);
    sq(&s.r.x,&s.al);add(&s.t,&s.h,&s.h);add(&s.t,&s.t,&s.t);
    add(&s.u,&s.t,&s.t);sub(&s.r.x,&s.r.x,&s.u);
    sub(&s.t,&s.t,&s.r.x);mul(&s.r.y,&s.al,&s.t);
    sq(&s.u,&s.g);add(&s.u,&s.u,&s.u);add(&s.u,&s.u,&s.u);add(&s.u,&s.u,&s.u);
    sub(&s.r.y,&s.r.y,&s.u);
    add(&s.t,&a->y,&a->z);sq(&s.r.z,&s.t);sub(&s.r.z,&s.r.z,&s.g);sub(&s.r.z,&s.r.z,&s.d);
    jcopy(out,&s.r);wifi_secure_zero(&s,sizeof s);
}
/* General Jacobian addition plus mask-selected exceptional cases. */
static void plus(jac *out,const jac *a,const jac *c){
    struct {num z1,z2,u1,u2,s1,s2,h,r,h2,h3,v,t; jac q,d;} s;
    sq(&s.z1,&a->z);sq(&s.z2,&c->z);
    mul(&s.u1,&a->x,&s.z2);mul(&s.u2,&c->x,&s.z1);
    mul(&s.t,&s.z2,&c->z);mul(&s.s1,&a->y,&s.t);
    mul(&s.t,&s.z1,&a->z);mul(&s.s2,&c->y,&s.t);
    sub(&s.h,&s.u2,&s.u1);sub(&s.r,&s.s2,&s.s1);
    sq(&s.h2,&s.h);mul(&s.h3,&s.h2,&s.h);mul(&s.v,&s.u1,&s.h2);
    sq(&s.q.x,&s.r);sub(&s.q.x,&s.q.x,&s.h3);sub(&s.q.x,&s.q.x,&s.v);sub(&s.q.x,&s.q.x,&s.v);
    sub(&s.t,&s.v,&s.q.x);mul(&s.q.y,&s.r,&s.t);mul(&s.t,&s.s1,&s.h3);sub(&s.q.y,&s.q.y,&s.t);
    mul(&s.t,&a->z,&c->z);mul(&s.q.z,&s.t,&s.h);
    twice(&s.d,a);jselect(&s.q,&s.q,&s.d,iszero(&s.h)&iszero(&s.r));
    jselect(&s.q,&s.q,c,iszero(&a->z));jselect(&s.q,&s.q,a,iszero(&c->z));
    jcopy(out,&s.q);wifi_secure_zero(&s,sizeof s);
}
int wifi_p256_scalar_valid(const uint8_t *s){if(!s)return 0;num k;decode(&k,s);unsigned ok=below(&k,&order)&(iszero(&k)^1u);wifi_secure_zero(&k,sizeof k);return (int)ok;}
int wifi_p256_scalar_add(const uint8_t *a,const uint8_t *c,uint8_t *out){
    if(!out)return 0;
    if(!a||!c){wifi_secure_zero(out,32);return 0;}
    num x,y,t;decode(&x,a);decode(&y,c);
    unsigned ok=below(&x,&order)&below(&y,&order);
    if(ok){addm(&t,&x,&y,&order);encode(out,&t);}else wifi_secure_zero(out,32);
    wifi_secure_zero(&x,sizeof x);wifi_secure_zero(&y,sizeof y);wifi_secure_zero(&t,sizeof t);return (int)ok;
}
int wifi_p256_mul(const uint8_t *scalar,const uint8_t *point,uint8_t *out){
    if(!out)return 0;
    jac a,r,d,t;num k;int ok=0;
    if(!scalar||!point||!wifi_p256_scalar_valid(scalar)||!load(&a,point))goto end;
    decode(&k,scalar);inf(&r);
    for(unsigned i=256;i>0;i--){twice(&d,&r);plus(&t,&d,&a);jselect(&r,&d,&t,bit(&k,i-1));}
    ok=store(out,&r);
end:
    if(!ok)wifi_secure_zero(out,64);
    wifi_secure_zero(&a,sizeof a);wifi_secure_zero(&r,sizeof r);wifi_secure_zero(&d,sizeof d);wifi_secure_zero(&t,sizeof t);wifi_secure_zero(&k,sizeof k);return ok;
}
int wifi_p256_add(const uint8_t *a,const uint8_t *c,uint8_t *out){
    if(!out)return 0;
    jac x,y,r;int ok=0;if(a&&c&&load(&x,a)&&load(&y,c)){plus(&r,&x,&y);ok=store(out,&r);}
    if(!ok)wifi_secure_zero(out,64);wifi_secure_zero(&x,sizeof x);wifi_secure_zero(&y,sizeof y);wifi_secure_zero(&r,sizeof r);return ok;
}
int wifi_p256_negate(const uint8_t *a,uint8_t *out){
    if(!out)return 0;
    jac x;int ok=a&&load(&x,a);if(ok){sub(&x.y,&zero,&x.y);encode(out,&x.x);encode(out+32,&x.y);}else wifi_secure_zero(out,64);
    wifi_secure_zero(&x,sizeof x);return ok;
}
int wifi_p256_from_x(const uint8_t *in,unsigned odd,uint8_t *out){
    if(!out)return 0;
    num x,y,t,u;int ok=0;if(!in||odd>1)goto end;
    decode(&x,in);unsigned canonical=below(&x,&p);
    selectn(&x,&zero,&x,canonical);
    rhs(&t,&x);power(&y,&t,&sqrt_exp);sq(&u,&y);
    ok=(int)equal(&u,&t);sub(&u,&zero,&y);selectn(&y,&y,&u,(y.v[0]&1)^odd);
    ok&=(int)((y.v[0]&1)==odd)&(int)canonical;
    encode(out,&x);encode(out+32,&y);
    {uint8_t mask=(uint8_t)(0u-(unsigned)ok);for(unsigned j=0;j<64;j++)out[j]&=mask;}
end:
    if(!ok)wifi_secure_zero(out,64);wifi_secure_zero(&x,sizeof x);wifi_secure_zero(&y,sizeof y);wifi_secure_zero(&t,sizeof t);wifi_secure_zero(&u,sizeof u);return ok;
}

/* SAE group 19 simplified SWU, Z=-10. Independent native arithmetic.
 * This is a mapping primitive, not RFC 9380 expand_message_xmd. */
static const num zmap={{0xfffffff5u,0xffffffffu,0xffffffffu,0x00000000u,0x00000000u,0x00000000u,0x00000001u,0xffffffffu}};
static const num minus_b_a={{0x629b756eu,0x6944bebfu,0x441be5a7u,0xcc5f023bu,0x7cdd823eu,0x3bf93f1cu,0xe368dbf8u,0x73976747u}};
static const num exceptional={{0x2375f224u,0xbdba1313u,0x20693090u,0x146fe6a0u,0xd94959d3u,0x6c65b982u,0x96bdaf99u,0xa528bd86u}};
static const num order_minus_one={{0xfc632550u,0xf3b9cac2u,0xa7179e84u,0xbce6faadu,0xffffffffu,0xffffffffu,0x00000000u,0xffffffffu}};
static void reduce_bytes(num *r,const uint8_t *in,unsigned n,const num *m){
    num t;copy(r,&zero);
    for(unsigned i=0;i<n;i++)for(unsigned j=8;j>0;j--){
        addm(r,r,r,m);addm(&t,r,&one,m);selectn(r,r,&t,(in[i]>>(j-1))&1);
    }
    wifi_secure_zero(&t,sizeof t);
}
int wifi_p256_h2e_scalar(const uint8_t in[32],uint8_t out[32]){
    if(!in||!out)return 0;
    num t;reduce_bytes(&t,in,32,&order_minus_one);(void)rawadd(&t,&t,&one);
    encode(out,&t);wifi_secure_zero(&t,sizeof t);return 1;
}
int wifi_p256_sswu(const uint8_t in[48],uint8_t out[64]){
    if(!in||!out)return 0;
    struct {num u,v,d,i,x1,x2,g1,g2,y1,y2,t,x,y;} s;
    reduce_bytes(&s.u,in,48,&p);
    sq(&s.v,&s.u);mul(&s.v,&s.v,&zmap);
    sq(&s.d,&s.v);add(&s.d,&s.d,&s.v);
    power(&s.i,&s.d,&inv_exp);add(&s.i,&s.i,&one);mul(&s.x1,&s.i,&minus_b_a);
    selectn(&s.x1,&s.x1,&exceptional,iszero(&s.d));
    mul(&s.x2,&s.v,&s.x1);
    rhs(&s.g1,&s.x1);rhs(&s.g2,&s.x2);
    power(&s.y1,&s.g1,&sqrt_exp);power(&s.y2,&s.g2,&sqrt_exp);
    sq(&s.t,&s.y1);unsigned first=equal(&s.t,&s.g1);
    sq(&s.t,&s.y2);unsigned second=equal(&s.t,&s.g2);
    selectn(&s.x,&s.x2,&s.x1,first);selectn(&s.y,&s.y2,&s.y1,first);
    sub(&s.t,&zero,&s.y);selectn(&s.y,&s.y,&s.t,(s.y.v[0]^s.u.v[0])&1);
    encode(out,&s.x);encode(out+32,&s.y);
    unsigned ok=first|second;uint8_t mask=(uint8_t)(0u-ok);
    for(unsigned j=0;j<64;j++)out[j]&=mask;
    wifi_secure_zero(&s,sizeof s);return (int)ok;
}
