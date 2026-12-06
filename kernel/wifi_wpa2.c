#include "wifi_wpa2.h"
#include "wifi_crypto.h"
#include "wifi_aes.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,size_t n){unsigned diff=0;while(n--)diff|=*a++^*b++;return !diff;}
static unsigned be16(const uint8_t *p){return (unsigned)p[0]<<8|p[1];}
static uint64_t counter(const uint8_t *p){uint64_t r=0;for(unsigned i=0;i<8;i++)r=r<<8|p[i];return r;}
static int nonzero(const uint8_t *p,size_t n){unsigned v=0;while(n--)v|=*p++;return v!=0;}
static int rsn_valid(const uint8_t *p,size_t n){return p&&n>=22&&n<=64&&p[0]==48&&p[1]==n-2;}
void wifi_wpa2_clear(wifi_wpa2 *s){if(s)wifi_secure_zero(s,sizeof *s);}
int wifi_wpa2_begin(wifi_wpa2 *s,const uint8_t *pmk,const uint8_t *ap,const uint8_t *sta,const uint8_t *nonce,
                    const uint8_t *arsn,size_t an,const uint8_t *srsn,size_t sn){
    if(!s||!pmk||!ap||!sta||!nonce||!nonzero(nonce,32)||!rsn_valid(arsn,an)||!rsn_valid(srsn,sn))return 0;
    wifi_wpa2_clear(s);cp(s->pmk,pmk,32);cp(s->ap,ap,6);cp(s->sta,sta,6);cp(s->snonce,nonce,32);
    cp(s->ap_rsn,arsn,an);cp(s->sta_rsn,srsn,sn);s->ap_len=an;s->sta_len=sn;s->state=1;return 1;
}
static size_t response(wifi_wpa2 *s,uint8_t *out,size_t cap,unsigned flags,const uint8_t *in,int message2){
    size_t n=99+(message2?s->sta_len:0);
    if(cap<n)return 0;
    wifi_secure_zero(out,n);out[0]=in[0];out[1]=3;out[2]=(n-4)>>8;out[3]=n-4;out[4]=2;out[5]=flags>>8;out[6]=flags;
    cp(out+9,in+9,8);
    if(message2){cp(out+17,s->snonce,32);out[98]=s->sta_len;cp(out+99,s->sta_rsn,s->sta_len);}
    uint8_t mic[20];wifi_hmac_sha1(s->ptk,16,out,n,mic);cp(out+81,mic,16);wifi_secure_zero(mic,sizeof mic);return n;
}
static int kde(wifi_wpa2 *s,const uint8_t *p,size_t n,uint8_t *gtk,unsigned *index){
    unsigned seen_rsn=0,seen_gtk=0;
    for(size_t i=0;i<n;){
        if(p[i]==221&&(i+1==n||p[i+1]==0)){for(size_t j=i+1;j<n;j++)if(p[j])return 0;break;}
        if(n-i<2||p[i+1]>n-i-2)return 0;
        unsigned len=p[i+1];
        if(p[i]==48){if(seen_rsn++||len+2!=s->ap_len||!eq(p+i,s->ap_rsn,s->ap_len))return 0;}
        else if(p[i]==221&&len==22&&p[i+2]==0&&p[i+3]==15&&p[i+4]==172&&p[i+5]==1){
            if(seen_gtk++||p[i+6]&0xf8||p[i+7])return 0;
            *index=p[i+6]&3;cp(gtk,p+i+8,16);
        }
        i+=len+2;
    }
    return seen_rsn==1&&seen_gtk==1;
}
size_t wifi_wpa2_step(wifi_wpa2 *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!s||!in||!out||n<99||n>619||in[0]<1||in[0]>3||in[1]!=3||in[4]!=2||be16(in+2)!=n-4||be16(in+97)!=n-99||be16(in+7)!=16)return 0;
    unsigned flags=be16(in+5);uint64_t r=counter(in+9);
    if(s->state==1&&flags==0x008a&&n==99&&nonzero(in+17,32)&&!eq(in+17,s->snonce,32)){
        if(cap<99+s->sta_len)return 0;
        cp(s->anonce,in+17,32);s->replay=r;
        if(!wifi_wpa2_ptk(s->pmk,s->ap,s->sta,s->anonce,s->snonce,s->ptk))return 0;
        size_t result=response(s,out,cap,0x010a,in,1);
        if(result)s->state=2;return result;
    }
    if(s->state!=2||flags!=0x13ca||r<=s->replay||!eq(in+17,s->anonce,32)||cap<99||
       !wifi_wpa2_mic_verify(s->ptk,in,n))return 0;
    uint8_t data[512],gtk[16];unsigned index=0;size_t result=0;
    if(wifi_aes_unwrap(s->ptk+16,in+99,n-99,data,sizeof data)&&kde(s,data,n-107,gtk,&index)){
        result=response(s,out,cap,0x030a,in,0);
        if(result){cp(s->gtk,gtk,16);s->gtk_index=index;s->replay=r;s->state=3;wifi_secure_zero(s->pmk,32);}
    }
    wifi_secure_zero(data,sizeof data);wifi_secure_zero(gtk,sizeof gtk);return result;
}
