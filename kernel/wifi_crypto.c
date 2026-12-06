/* WPA2-Personal key derivation. No password recovery or credential logging.
 * Portable implementation for the DEVIL station supplicant; not a complete handshake. */
#include "wifi_crypto.h"
typedef struct {uint32_t h[5];uint64_t bytes;uint8_t block[64];unsigned used;} sha1;
void wifi_secure_zero(void *p,size_t n){volatile uint8_t *v=p;while(n--)*v++=0;}
static void copy(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static uint32_t rol(uint32_t v,unsigned n){return (v<<n)|(v>>(32-n));}
static void transform(sha1 *s){
    uint32_t w[80];
    for(unsigned i=0;i<16;i++){const uint8_t *p=s->block+4*i;w[i]=(uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
    for(unsigned i=16;i<80;i++)w[i]=rol(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
    uint32_t a=s->h[0],b=s->h[1],c=s->h[2],d=s->h[3],e=s->h[4];
    for(unsigned i=0;i<80;i++){
        uint32_t f,k;
        if(i<20){f=(b&c)|(~b&d);k=0x5a827999u;}
        else if(i<40){f=b^c^d;k=0x6ed9eba1u;}
        else if(i<60){f=(b&c)|(b&d)|(c&d);k=0x8f1bbcdcu;}
        else{f=b^c^d;k=0xca62c1d6u;}
        uint32_t t=rol(a,5)+f+e+k+w[i];e=d;d=c;c=rol(b,30);b=a;a=t;
    }
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;
    wifi_secure_zero(w,sizeof w);
}
static void init(sha1 *s){
    s->h[0]=0x67452301;s->h[1]=0xefcdab89;s->h[2]=0x98badcfe;s->h[3]=0x10325476;s->h[4]=0xc3d2e1f0;s->bytes=0;s->used=0;
}
static void update(sha1 *s,const uint8_t *p,size_t n){
    s->bytes+=n;
    while(n--){s->block[s->used++]=*p++;if(s->used==64){transform(s);s->used=0;}}
}
static void finish(sha1 *s,uint8_t out[20]){
    uint64_t bits=s->bytes*8;
    s->block[s->used++]=0x80;
    if(s->used>56){while(s->used<64)s->block[s->used++]=0;transform(s);s->used=0;}
    while(s->used<56)s->block[s->used++]=0;
    for(unsigned i=0;i<8;i++)s->block[56+i]=(uint8_t)(bits>>(56-8*i));
    transform(s);
    for(unsigned i=0;i<20;i++)out[i]=(uint8_t)(s->h[i/4]>>(24-8*(i%4)));
    wifi_secure_zero(s,sizeof *s);
}
static void hmac_parts(const uint8_t *key,size_t kn,const uint8_t *p,size_t n,const uint8_t *q,size_t m,const uint8_t *r,size_t z,uint8_t out[20]){
    sha1 s;uint8_t k[64],inner[20];wifi_secure_zero(k,sizeof k);
    if(kn>64){init(&s);update(&s,key,kn);finish(&s,k);}else copy(k,key,kn);
    for(unsigned i=0;i<64;i++)k[i]^=0x36;
    init(&s);update(&s,k,64);update(&s,p,n);update(&s,q,m);update(&s,r,z);finish(&s,inner);
    for(unsigned i=0;i<64;i++)k[i]^=0x36^0x5c;
    init(&s);update(&s,k,64);update(&s,inner,20);finish(&s,out);
    wifi_secure_zero(k,sizeof k);wifi_secure_zero(inner,sizeof inner);
}
void wifi_hmac_sha1(const uint8_t *key,size_t kn,const uint8_t *p,size_t n,uint8_t out[20]){hmac_parts(key,kn,p,n,0,0,0,0,out);}
int wifi_wpa2_pmk(const uint8_t *pass,size_t pn,const uint8_t *ssid,size_t sn,uint8_t out[32]){
    if(!pass||!ssid||!out||pn<8||pn>63||sn<1||sn>32)return 0;
    for(size_t i=0;i<pn;i++)if(pass[i]<32||pass[i]>126)return 0;
    uint8_t salt[36],u[20],t[20];copy(salt,ssid,sn);
    salt[sn]=salt[sn+1]=salt[sn+2]=0;
    for(unsigned block=1;block<=2;block++){
        salt[sn+3]=(uint8_t)block;
        wifi_hmac_sha1(pass,pn,salt,sn+4,u);copy(t,u,20);
        for(unsigned i=1;i<4096;i++){wifi_hmac_sha1(pass,pn,u,20,u);for(unsigned j=0;j<20;j++)t[j]^=u[j];}
        copy(out+20*(block-1),t,block==1?20:12);
    }
    wifi_secure_zero(salt,sizeof salt);wifi_secure_zero(u,sizeof u);wifi_secure_zero(t,sizeof t);return 1;
}
static void ordered(uint8_t *out,const uint8_t *a,const uint8_t *b,unsigned n){
    unsigned i=0;while(i<n&&a[i]==b[i])i++;
    if(i<n&&a[i]>b[i]){const uint8_t *x=a;a=b;b=x;}
    copy(out,a,n);copy(out+n,b,n);
}
int wifi_wpa2_ptk(const uint8_t pmk[32],const uint8_t ap[6],const uint8_t sta[6],const uint8_t anonce[32],const uint8_t snonce[32],uint8_t out[48]){
    if(!pmk||!ap||!sta||!anonce||!snonce||!out)return 0;
    static const uint8_t label[]="Pairwise key expansion";
    uint8_t context[77],digest[20];
    ordered(context,ap,sta,6);ordered(context+12,anonce,snonce,32);
    for(unsigned i=0;i<3;i++){
        context[76]=(uint8_t)i;
        hmac_parts(pmk,32,label,sizeof label,context,sizeof context,0,0,digest);
        copy(out+20*i,digest,i==2?8:20);
    }
    wifi_secure_zero(context,sizeof context);wifi_secure_zero(digest,sizeof digest);return 1;
}
int wifi_wpa2_mic_verify(const uint8_t kck[16],const uint8_t *eapol,size_t n){
    /* EAPOL-Key descriptor version 2, HMAC-SHA1-128; MIC at bytes 81..96. */
    if(!kck||!eapol||n<99||n>4096||eapol[1]!=3||eapol[4]!=2||
       ((size_t)eapol[2]<<8|eapol[3])!=n-4||(eapol[6]&7)!=2||!(eapol[5]&1)||
       ((size_t)eapol[97]<<8|eapol[98])!=n-99)return 0;
    uint8_t zero[16]={0},digest[20];
    hmac_parts(kck,16,eapol,81,zero,16,eapol+97,n-97,digest);
    unsigned diff=0;for(unsigned i=0;i<16;i++)diff|=digest[i]^eapol[81+i];
    wifi_secure_zero(digest,sizeof digest);return !diff;
}
