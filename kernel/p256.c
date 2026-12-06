#include "p256.h"
typedef struct { uint32_t w[8]; } num;
typedef struct { num x,y; int infinity; } point;
static const num P={{0xffffffff,0xffffffff,0xffffffff,0,0,0,1,0xffffffff}};
static const num N={{0xfc632551,0xf3b9cac2,0xa7179e84,0xbce6faad,0xffffffff,0xffffffff,0,0xffffffff}};
static const num B={{0x27d2604b,0x3bce3c3e,0xcc53b0f6,0x651d06b0,0x769886bc,0xb3ebbd55,0xaa3a93e7,0x5ac635d8}};
static const point G={{{0xd898c296,0xf4a13945,0x2deb33a0,0x77037d81,0x63a440f2,0xf8bce6e5,0xe12c4247,0x6b17d1f2}},{{0x37bf51f5,0xcbb64068,0x6b315ece,0x2bce3357,0x7c0f9e16,0x8ee7eb4a,0xfe1a7f9b,0x4fe342e2}},0};
static const num ONE={{1}}, ZERO={{0}};
static int cmp(num a,num b){for(int i=7;i>=0;i--) {if(a.w[i]>b.w[i])return 1;if(a.w[i]<b.w[i])return -1;}return 0;}
static int bit(num a,unsigned i){return (a.w[i/32]>>(i%32))&1u;}
static num rawsub(num a,num b){uint64_t borrow=0;for(unsigned i=0;i<8;i++){uint64_t v=(uint64_t)b.w[i]+borrow;uint64_t x=a.w[i];a.w[i]=(uint32_t)(x-v);borrow=x<v;}return a;}
static num add(num a,num b){uint64_t carry=0;for(unsigned i=0;i<8;i++){uint64_t v=(uint64_t)a.w[i]+b.w[i]+carry;a.w[i]=(uint32_t)v;carry=v>>32;}if(carry||cmp(a,P)>=0)a=rawsub(a,P);return a;}
static num sub(num a,num b){if(cmp(a,b)>=0)return rawsub(a,b);return rawsub(P,rawsub(b,a));}
static num mul(num a,num b){num r=ZERO;for(unsigned i=0;i<256;i++){if(bit(b,i))r=add(r,a);a=add(a,a);}return r;}
static num sq(num a){return mul(a,a);}
static num triple(num a){return add(add(a,a),a);}
static num inv(num a){num e=rawsub(P,add(ONE,ONE)),r=ONE;for(int i=255;i>=0;i--){r=sq(r);if(bit(e,(unsigned)i))r=mul(r,a);}return r;}
static num decode(const uint8_t *b){num r=ZERO;for(unsigned i=0;i<32;i++)r.w[i/4]|=(uint32_t)b[31-i]<<((i%4)*8);return r;}
static void encode(uint8_t *b,num r){for(unsigned i=0;i<32;i++)b[31-i]=(uint8_t)(r.w[i/4]>>((i%4)*8));}
static int parse(point *r,const uint8_t *b){if(!b||b[0]!=4)return 0;r->x=decode(b+1);r->y=decode(b+33);r->infinity=0;if(cmp(r->x,P)>=0||cmp(r->y,P)>=0)return 0;return cmp(sq(r->y),add(sub(mul(sq(r->x),r->x),triple(r->x)),B))==0;}
static point sum(point a,point b){
 if(a.infinity)return b;
 if(b.infinity)return a;
 num slope;
 if(cmp(a.x,b.x)==0){
  if(cmp(a.y,b.y)!=0||cmp(a.y,ZERO)==0)return (point){.infinity=1};
  slope=mul(sub(triple(sq(a.x)),triple(ONE)),inv(add(a.y,a.y)));
 }else slope=mul(sub(b.y,a.y),inv(sub(b.x,a.x)));
 num x=sub(sub(sq(slope),a.x),b.x);
 num y=sub(mul(slope,sub(a.x,x)),a.y);
 return (point){x,y,0};
}
static int multiply(uint8_t *out,const uint8_t *scalar,point a){
 if(!out||!scalar)return 0;
 num k=decode(scalar);
 if(cmp(k,ZERO)==0||cmp(k,N)>=0)return 0;
 point r={.infinity=1};
 for(int i=255;i>=0;i--){r=sum(r,r);if(bit(k,(unsigned)i))r=sum(r,a);}
 if(r.infinity)return 0;
 out[0]=4;encode(out+1,r.x);encode(out+33,r.y);return 1;
}
int p256_validate(const uint8_t b[65]){point r;return parse(&r,b);}
int p256_mul_public(uint8_t out[65],const uint8_t scalar[32],const uint8_t b[65]){point a;if(!parse(&a,b))return 0;return multiply(out,scalar,a);}
int p256_base_mul_public(uint8_t out[65],const uint8_t scalar[32]){return multiply(out,scalar,G);}
