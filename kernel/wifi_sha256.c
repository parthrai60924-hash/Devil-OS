#include "wifi_sha256.h"
#include "wifi_crypto.h"
typedef struct {uint32_t h[8];uint64_t len;uint8_t b[64];unsigned used;} sha256;
static const uint32_t k[64]={
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static uint32_t rr(uint32_t v,unsigned n){return v>>n|v<<(32-n);}
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static void block(sha256 *s){
    uint32_t w[64];
    for(unsigned i=0;i<16;i++){uint8_t *p=s->b+4*i;w[i]=(uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
    for(unsigned i=16;i<64;i++){
        uint32_t a=w[i-15],b=w[i-2];
        w[i]=w[i-16]+(rr(a,7)^rr(a,18)^(a>>3))+w[i-7]+(rr(b,17)^rr(b,19)^(b>>10));
    }
    uint32_t a=s->h[0],b=s->h[1],c=s->h[2],d=s->h[3],e=s->h[4],f=s->h[5],g=s->h[6],h=s->h[7];
    for(unsigned i=0;i<64;i++){
        uint32_t t=h+(rr(e,6)^rr(e,11)^rr(e,25))+((e&f)^(~e&g))+k[i]+w[i];
        uint32_t u=(rr(a,2)^rr(a,13)^rr(a,22))+((a&b)^(a&c)^(b&c));
        h=g;g=f;f=e;e=d+t;d=c;c=b;b=a;a=t+u;
    }
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
    wifi_secure_zero(w,sizeof w);
}
static void init(sha256 *s){
    s->h[0]=0x6a09e667;s->h[1]=0xbb67ae85;s->h[2]=0x3c6ef372;s->h[3]=0xa54ff53a;
    s->h[4]=0x510e527f;s->h[5]=0x9b05688c;s->h[6]=0x1f83d9ab;s->h[7]=0x5be0cd19;s->len=0;s->used=0;
}
static void update(sha256 *s,const uint8_t *p,size_t n){
    s->len+=n;while(n--){s->b[s->used++]=*p++;if(s->used==64){block(s);s->used=0;}}
}
static void finish(sha256 *s,uint8_t *out){
    uint64_t bits=s->len*8;s->b[s->used++]=128;
    if(s->used>56){while(s->used<64)s->b[s->used++]=0;block(s);s->used=0;}
    while(s->used<56)s->b[s->used++]=0;
    for(unsigned i=0;i<8;i++)s->b[56+i]=bits>>(56-8*i);
    block(s);for(unsigned i=0;i<32;i++)out[i]=s->h[i/4]>>(24-8*(i%4));wifi_secure_zero(s,sizeof *s);
}
void wifi_hmac_sha256(const uint8_t *key,size_t kn,const uint8_t *p,size_t n,uint8_t out[32]){
    uint8_t pad[64],inner[32];sha256 s;wifi_secure_zero(pad,64);
    if(kn>64){init(&s);update(&s,key,kn);finish(&s,pad);}else cp(pad,key,kn);
    for(unsigned i=0;i<64;i++)pad[i]^=0x36;
    init(&s);update(&s,pad,64);update(&s,p,n);finish(&s,inner);
    for(unsigned i=0;i<64;i++)pad[i]^=0x36^0x5c;
    init(&s);update(&s,pad,64);update(&s,inner,32);finish(&s,out);
    wifi_secure_zero(pad,64);wifi_secure_zero(inner,32);
}
int wifi_kdf_sha256(const uint8_t *key,size_t kn,const uint8_t *label,size_t ln,const uint8_t *ctx,size_t cn,uint8_t *out,size_t n){
    if(!key||!kn||!label||!ln||ln>64||!ctx||cn>128||!out||!n||n>128)return 0;
    uint8_t p[196],digest[32];cp(p+2,label,ln);cp(p+2+ln,ctx,cn);
    unsigned bits=(unsigned)n*8;p[2+ln+cn]=bits;p[3+ln+cn]=bits>>8;
    for(unsigned i=1;n;i++){p[0]=i;p[1]=i>>8;wifi_hmac_sha256(key,kn,p,4+ln+cn,digest);size_t take=n<32?n:32;cp(out,digest,take);out+=take;n-=take;}
    wifi_secure_zero(p,sizeof p);wifi_secure_zero(digest,32);return 1;
}

/* 802.11r key hierarchy for the SHA-256 (256-bit PMK) suites only. */
static void ft_hash(const uint8_t *p,size_t n,uint8_t out[32]){
    sha256 s;init(&s);update(&s,p,n);finish(&s,out);
}
int wifi_ft_pmk_r0(const uint8_t xxkey[32],const uint8_t *ssid,size_t sn,
    const uint8_t mdid[2],const uint8_t *r0kh,size_t rn,
    const uint8_t s0kh[6],uint8_t pmk[32],uint8_t name[16]){
    uint8_t ctx[90],derived[48],namebuf[22],hash[32];
    if(pmk)wifi_secure_zero(pmk,32);
    if(name)wifi_secure_zero(name,16);
    if(!xxkey||!ssid||!sn||sn>32||!mdid||!r0kh||!rn||rn>48||!s0kh||!pmk||!name)return 0;
    size_t n=0;ctx[n++]=(uint8_t)sn;cp(ctx+n,ssid,sn);n+=sn;
    cp(ctx+n,mdid,2);n+=2;ctx[n++]=(uint8_t)rn;
    cp(ctx+n,r0kh,rn);n+=rn;cp(ctx+n,s0kh,6);n+=6;
    if(!wifi_kdf_sha256(xxkey,32,(const uint8_t *)"FT-R0",5,ctx,n,derived,48)){
        wifi_secure_zero(ctx,sizeof ctx);wifi_secure_zero(derived,sizeof derived);return 0;
    }
    cp(namebuf,(const uint8_t *)"FT-R0N",6);cp(namebuf+6,derived+32,16);
    ft_hash(namebuf,sizeof namebuf,hash);cp(pmk,derived,32);cp(name,hash,16);
    wifi_secure_zero(ctx,sizeof ctx);wifi_secure_zero(derived,sizeof derived);
    wifi_secure_zero(namebuf,sizeof namebuf);wifi_secure_zero(hash,sizeof hash);return 1;
}
int wifi_ft_pmk_r1(const uint8_t r0[32],const uint8_t r0name[16],
    const uint8_t r1kh[6],const uint8_t s1kh[6],uint8_t pmk[32],uint8_t name[16]){
    uint8_t ctx[12],namebuf[34],hash[32];
    if(pmk)wifi_secure_zero(pmk,32);
    if(name)wifi_secure_zero(name,16);
    if(!r0||!r0name||!r1kh||!s1kh||!pmk||!name)return 0;
    cp(ctx,r1kh,6);cp(ctx+6,s1kh,6);
    if(!wifi_kdf_sha256(r0,32,(const uint8_t *)"FT-R1",5,ctx,sizeof ctx,pmk,32)){
        wifi_secure_zero(ctx,sizeof ctx);return 0;
    }
    cp(namebuf,(const uint8_t *)"FT-R1N",6);cp(namebuf+6,r0name,16);
    cp(namebuf+22,ctx,12);ft_hash(namebuf,sizeof namebuf,hash);cp(name,hash,16);
    wifi_secure_zero(ctx,sizeof ctx);wifi_secure_zero(namebuf,sizeof namebuf);
    wifi_secure_zero(hash,sizeof hash);return 1;
}

/* One-shot SHA-256 for firmware pinning; same core as the HMAC/KDF users. */
void wifi_sha256(const uint8_t *p,size_t n,uint8_t out[32]){
    sha256 s;init(&s);if(n)update(&s,p,n);finish(&s,out);
}
