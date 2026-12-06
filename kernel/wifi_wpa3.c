#include "wifi_wpa3.h"
#include "wifi_sha256.h"
#include "wifi_aes.h"
#include "wifi_crypto.h"
#include "random.h"
static const uint8_t rsn[]={48,26,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,8,192,0,0,0,0,15,172,6};
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,size_t n){unsigned v=0;while(n--)v|=*a++^*b++;return !v;}
static int nonzero(const uint8_t *p,size_t n){unsigned v=0;while(n--)v|=*p++;return v!=0;}
static unsigned be16(const uint8_t *p){return (unsigned)p[0]<<8|p[1];}
static uint64_t be64(const uint8_t *p){uint64_t x=0;for(unsigned i=0;i<8;i++)x=x<<8|p[i];return x;}
static uint64_t le48(const uint8_t *p){uint64_t x=0;for(unsigned i=0;i<6;i++)x|=(uint64_t)p[i]<<(8*i);return x;}
void wifi_wpa3_clear(wifi_wpa3 *s){if(s)wifi_secure_zero(s,sizeof *s);}
int wifi_wpa3_begin_nonce(wifi_wpa3 *s,wifi_sae_session *a,const uint8_t nonce[32]){
    if(!s||!a||a->state!=4||!nonce||!nonzero(nonce,32))return 0;
    wifi_wpa3_clear(s);
    cp(s->sta,a->own_mac,6);cp(s->ap,a->peer_mac,6);
    if(!wifi_sae_export(a,s->pmk,s->pmkid)){wifi_wpa3_clear(s);return 0;}
    cp(s->snonce,nonce,32);s->state=1;s->pmk_valid=1;return 1;
}
int wifi_wpa3_begin(wifi_wpa3 *s,wifi_sae_session *a){
    uint8_t nonce[32];if(!s||!a)return 0;
    if(!random_bytes(nonce,32)){wifi_wpa3_clear(s);wifi_sae_abort(a);return 0;}
    int ok=wifi_wpa3_begin_nonce(s,a,nonce);wifi_secure_zero(nonce,32);return ok;
}
static void ordered(uint8_t *out,const uint8_t *a,const uint8_t *b,unsigned n){
    unsigned i=0;while(i<n&&a[i]==b[i])i++;
    if(i<n&&a[i]>b[i]){const uint8_t *t=a;a=b;b=t;}cp(out,a,n);cp(out+n,b,n);
}
static int ptk(wifi_wpa3 *s){
    uint8_t context[76];static const uint8_t label[]="Pairwise key expansion";
    ordered(context,s->ap,s->sta,6);ordered(context+12,s->anonce,s->snonce,32);
    int ok=wifi_kdf_sha256(s->pmk,32,label,sizeof label-1,context,76,s->ptk,48);
    wifi_secure_zero(context,sizeof context);return ok;
}
static size_t reply(wifi_wpa3 *s,uint8_t *out,size_t cap,const uint8_t *in,int m2){
    size_t n=99+(m2?sizeof rsn:0);
    if(cap<n)return 0;
    wifi_secure_zero(out,n);out[0]=in[0];out[1]=3;out[2]=(n-4)>>8;out[3]=n-4;out[4]=2;out[5]=m2?1:3;out[6]=8;
    cp(out+9,in+9,8);
    if(m2){cp(out+17,s->snonce,32);out[98]=sizeof rsn;cp(out+99,rsn,sizeof rsn);out[120]|=(uint8_t)(s->local_spp>>8);}
    uint8_t tag[16];int ok=wifi_aes_cmac(s->ptk,out,n,tag);if(ok)cp(out+81,tag,16);wifi_secure_zero(tag,16);return ok?n:0;
}
static int mic(const wifi_wpa3 *s,const uint8_t *in,size_t n){
    uint8_t b[619],tag[16];cp(b,in,n);wifi_secure_zero(b+81,16);
    int ok=wifi_aes_cmac(s->ptk,b,n,tag)&&eq(tag,in+81,16);
    wifi_secure_zero(b,sizeof b);wifi_secure_zero(tag,16);return ok;
}
static int keys(wifi_wpa3 *s,const uint8_t *p,size_t n){
    unsigned seen=0,gi=0,ii=0;uint64_t ipn=0;uint8_t gtk[16],igtk[16];int ok=0;
    for(size_t i=0;i<n;){
        if(p[i]==221&&(i+1==n||p[i+1]==0)){for(size_t j=i+1;j<n;j++)if(p[j])goto end;break;}
        if(n-i<2||p[i+1]>n-i-2)goto end;
        unsigned len=p[i+1];const uint8_t *v=p+i+2;
        if(p[i]==48){uint8_t expected[sizeof rsn];cp(expected,rsn,sizeof rsn);expected[21]|=(uint8_t)(s->ap_spp>>8);
            if((seen&1)||len+2!=sizeof rsn||!eq(p+i,expected,sizeof expected))goto end;seen|=1;}
        else if(p[i]==221&&len>=4&&v[0]==0&&v[1]==15&&v[2]==172){
            if(v[3]==1){
                if((seen&2)||len!=22||(v[4]&0xf8)||v[5]||!(v[4]&3))goto end;
                gi=v[4]&3;cp(gtk,v+6,16);seen|=2;
            }else if(v[3]==9){
                if((seen&4)||len!=28||v[5]||(v[4]!=4&&v[4]!=5))goto end;
                ii=v[4];ipn=le48(v+6);cp(igtk,v+12,16);seen|=4;
            }
        }
        i+=len+2;
    }
    if(seen==7){s->gtk_id=gi;s->igtk_id=ii;s->ipn=ipn;cp(s->gtk,gtk,16);cp(s->igtk,igtk,16);ok=1;}
end:
    wifi_secure_zero(gtk,16);wifi_secure_zero(igtk,16);return ok;
}
size_t wifi_wpa3_step(wifi_wpa3 *s,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!s||!in||!out||in==out||n<99||n>619||in[0]<1||in[0]>3||in[1]!=3||in[4]!=2||be16(in+2)!=n-4||be16(in+97)!=n-99||be16(in+7)!=16)return 0;
    unsigned flags=be16(in+5);uint64_t replay=be64(in+9);
    if((s->state==1||(s->state==2&&replay==s->replay&&eq(in+17,s->anonce,32)))&&flags==0x0088&&nonzero(in+17,32)&&!eq(in+17,s->snonce,32)){
        /* Accept an empty M1 or a single correctly matching PMKID KDE. */
        if(n!=99&&(n!=121||in[99]!=221||in[100]!=20||in[101]!=0||in[102]!=15||in[103]!=172||in[104]!=4||!eq(in+105,s->pmkid,16)))return 0;
        if(cap<99+sizeof rsn)return 0;
        cp(s->anonce,in+17,32);s->replay=replay;if(!ptk(s))return 0;
        size_t r=reply(s,out,cap,in,1);if(r)s->state=2;return r;
    }
    if(s->state==3&&flags==0x13c8&&replay==s->replay&&eq(in+81,s->last_m3,16)&&mic(s,in,n))return reply(s,out,cap,in,0);
    if(s->state!=2||flags!=0x13c8||replay<=s->replay||!eq(in+17,s->anonce,32)||cap<99||
       in[71]||in[72]||!mic(s,in,n))return 0;
    uint8_t data[512];size_t r=0;
    if(wifi_aes_unwrap(s->ptk+16,in+99,n-99,data,sizeof data)&&keys(s,data,n-107)){
        r=reply(s,out,cap,in,0);
        if(r){s->replay=replay;s->group_rsc=le48(in+65);s->state=3;cp(s->last_m3,in+81,16);}
    }
    wifi_secure_zero(data,sizeof data);return r;
}
int wifi_wpa3_install_bip(wifi_wpa3 *s,wifi_bip *b,int sent){
    if(!s||s->state!=3||!sent||!b||!wifi_bip_install(b,s->igtk,s->igtk_id,s->ipn))return 0;
    wifi_secure_zero(s->igtk,16);wifi_secure_zero(s->pmk,32);s->pmk_valid=0;s->state=4;return 1;
}
