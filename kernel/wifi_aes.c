/* Experimental portable AES-128 / RFC 3394 / RFC 3610.
 * Fixed-iteration arithmetic, no secret-indexed lookup tables.
 * Requires independent review before use with real credentials. */
#include "wifi_aes.h"
#include "wifi_crypto.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static uint8_t mul(uint8_t a,uint8_t b){
    uint8_t r=0;
    for(unsigned i=0;i<8;i++){r^=a&(uint8_t)(0u-(b&1));a=(uint8_t)((a<<1)^(0x1b&(0u-(a>>7))));b>>=1;}
    return r;
}
static uint8_t inv(uint8_t a){
    uint8_t x=a,r=1;
    for(unsigned i=0;i<8;i++){if((254u>>i)&1)r=mul(r,x);x=mul(x,x);}
    return r;
}
static uint8_t rot(uint8_t a,unsigned n){return (uint8_t)((a<<n)|(a>>(8-n)));}
static uint8_t sub(uint8_t a){a=inv(a);return a^rot(a,1)^rot(a,2)^rot(a,3)^rot(a,4)^0x63;}
static uint8_t unsub(uint8_t a){return inv(rot(a,1)^rot(a,3)^rot(a,6)^5);}
static void expand(const uint8_t *key,uint8_t k[176]){
    cp(k,key,16);uint8_t rc=1;
    for(unsigned i=16;i<176;i+=4){
        uint8_t t[4];cp(t,k+i-4,4);
        if(i%16==0){uint8_t z=t[0];t[0]=sub(t[1])^rc;t[1]=sub(t[2]);t[2]=sub(t[3]);t[3]=sub(z);rc=mul(rc,2);}
        for(unsigned j=0;j<4;j++)k[i+j]=k[i+j-16]^t[j];
        wifi_secure_zero(t,4);
    }
}
static void add(uint8_t *s,const uint8_t *k){for(unsigned i=0;i<16;i++)s[i]^=k[i];}
static void shift(uint8_t *s,int backwards){
    uint8_t t[16];cp(t,s,16);
    for(unsigned c=0;c<4;c++)for(unsigned r=0;r<4;r++)s[4*c+r]=t[4*((c+(backwards?4-r:r))%4)+r];
    wifi_secure_zero(t,16);
}
static void mix(uint8_t *s,int back){
    for(unsigned i=0;i<16;i+=4){
        uint8_t a=s[i],b=s[i+1],c=s[i+2],d=s[i+3];
        uint8_t u=back?14:2,v=back?11:3,w=back?13:1,x=back?9:1;
        s[i]=mul(u,a)^mul(v,b)^mul(w,c)^mul(x,d);
        s[i+1]=mul(x,a)^mul(u,b)^mul(v,c)^mul(w,d);
        s[i+2]=mul(w,a)^mul(x,b)^mul(u,c)^mul(v,d);
        s[i+3]=mul(v,a)^mul(w,b)^mul(x,c)^mul(u,d);
    }
}
static void encrypt(const uint8_t *k,uint8_t *s){
    add(s,k);
    for(unsigned r=1;r<=10;r++){for(unsigned i=0;i<16;i++)s[i]=sub(s[i]);shift(s,0);if(r<10)mix(s,0);add(s,k+16*r);}
}
static void decrypt(const uint8_t *k,uint8_t *s){
    add(s,k+160);
    for(int r=9;r>=0;r--){shift(s,1);for(unsigned i=0;i<16;i++)s[i]=unsub(s[i]);add(s,k+16*r);if(r)mix(s,1);}
}
int wifi_aes_unwrap(const uint8_t key[16],const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!key||!in||!out||n<24||n>520||n%8||cap<n-8)return 0;
    uint8_t k[176],b[16];expand(key,k);cp(b,in,8);cp(out,in+8,n-8);
    unsigned count=(unsigned)(n/8-1);
    for(int j=5;j>=0;j--)for(unsigned i=count;i;i--){
        unsigned t=count*(unsigned)j+i;
        for(unsigned z=0;z<4;z++)b[7-z]^=(uint8_t)(t>>(8*z));
        cp(b+8,out+8*(i-1),8);decrypt(k,b);cp(out+8*(i-1),b+8,8);
    }
    unsigned diff=0;for(unsigned i=0;i<8;i++)diff|=b[i]^0xa6;
    wifi_secure_zero(k,sizeof k);wifi_secure_zero(b,sizeof b);
    if(diff)wifi_secure_zero(out,n-8);
    return !diff;
}
static void macblock(const uint8_t *k,uint8_t *mac,const uint8_t *b){
    for(unsigned i=0;i<16;i++)mac[i]^=b[i];encrypt(k,mac);
}
static void auth(const uint8_t *k,const uint8_t *nonce,const uint8_t *aad,size_t an,const uint8_t *p,size_t n,uint8_t *mac){
    uint8_t b[16]={0};b[0]=(an?0x40:0)|0x19;cp(b+1,nonce,13);b[14]=n>>8;b[15]=n;
    wifi_secure_zero(mac,16);macblock(k,mac,b);
    if(an){
        wifi_secure_zero(b,16);b[0]=an>>8;b[1]=an;
        size_t first=an<14?an:14;cp(b+2,aad,first);macblock(k,mac,b);aad+=first;an-=first;
        while(an){size_t take=an<16?an:16;wifi_secure_zero(b,16);cp(b,aad,take);macblock(k,mac,b);aad+=take;an-=take;}
    }
    while(n){size_t take=n<16?n:16;wifi_secure_zero(b,16);cp(b,p,take);macblock(k,mac,b);p+=take;n-=take;}
    wifi_secure_zero(b,16);
}
static void counter(const uint8_t *k,const uint8_t *nonce,unsigned i,uint8_t *b){
    b[0]=1;cp(b+1,nonce,13);b[14]=i>>8;b[15]=i;encrypt(k,b);
}
static void crypt(const uint8_t *k,const uint8_t *nonce,const uint8_t *p,size_t n,uint8_t *out){
    uint8_t b[16];unsigned i=1;
    while(n){counter(k,nonce,i++,b);size_t take=n<16?n:16;for(size_t j=0;j<take;j++)out[j]=p[j]^b[j];out+=take;p+=take;n-=take;}
    wifi_secure_zero(b,16);
}
static int valid(const uint8_t *key,const uint8_t *nonce,const uint8_t *aad,size_t an,const uint8_t *p,size_t n,uint8_t *out,const uint8_t *tag){
    return key&&nonce&&(!an||aad)&&an<=64&&p&&n<=4096&&out&&tag;
}
int wifi_ccm_encrypt(const uint8_t key[16],const uint8_t nonce[13],const uint8_t *aad,size_t an,const uint8_t *p,size_t n,uint8_t *out,uint8_t tag[8]){
    if(!valid(key,nonce,aad,an,p,n,out,tag))return 0;
    uint8_t k[176],mac[16],b[16];expand(key,k);auth(k,nonce,aad,an,p,n,mac);counter(k,nonce,0,b);
    for(unsigned i=0;i<8;i++)tag[i]=mac[i]^b[i];
    crypt(k,nonce,p,n,out);wifi_secure_zero(k,sizeof k);wifi_secure_zero(mac,16);wifi_secure_zero(b,16);return 1;
}
int wifi_ccm_decrypt(const uint8_t key[16],const uint8_t nonce[13],const uint8_t *aad,size_t an,const uint8_t *p,size_t n,const uint8_t tag[8],uint8_t *out){
    if(!valid(key,nonce,aad,an,p,n,out,tag))return 0;
    uint8_t k[176],mac[16],b[16];expand(key,k);crypt(k,nonce,p,n,out);auth(k,nonce,aad,an,out,n,mac);counter(k,nonce,0,b);
    unsigned diff=0;for(unsigned i=0;i<8;i++)diff|=tag[i]^mac[i]^b[i];
    wifi_secure_zero(k,sizeof k);wifi_secure_zero(mac,16);wifi_secure_zero(b,16);
    if(diff)wifi_secure_zero(out,n);
    return !diff;
}

/* RFC 4493 AES-CMAC for management integrity and AKM-specific MIC. */
static void dbl(uint8_t b[16]){
    unsigned msb=b[0]>>7;
    for(unsigned i=0;i<15;i++)b[i]=(uint8_t)(b[i]<<1|b[i+1]>>7);
    b[15]=(uint8_t)(b[15]<<1)^(0x87&(0u-msb));
}
int wifi_aes_cmac(const uint8_t key[16],const uint8_t *p,size_t n,uint8_t out[16]){
    if(!key||(!p&&n)||!out||n>4096)return 0;
    uint8_t k[176],subkey[16],mac[16],last[16];expand(key,k);
    wifi_secure_zero(subkey,16);encrypt(k,subkey);dbl(subkey);
    wifi_secure_zero(mac,16);
    while(n>16){macblock(k,mac,p);p+=16;n-=16;}
    wifi_secure_zero(last,16);cp(last,p,n);
    if(n!=16){last[n]=0x80;dbl(subkey);}
    for(unsigned i=0;i<16;i++)last[i]^=subkey[i];
    macblock(k,mac,last);cp(out,mac,16);
    wifi_secure_zero(k,sizeof k);wifi_secure_zero(subkey,16);wifi_secure_zero(mac,16);wifi_secure_zero(last,16);return 1;
}
