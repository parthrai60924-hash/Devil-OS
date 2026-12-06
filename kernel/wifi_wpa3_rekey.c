#include "wifi_wpa3_rekey.h"
#include "wifi_aes.h"
#include "wifi_crypto.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static unsigned eq(const uint8_t *a,const uint8_t *b,size_t n){unsigned v=0;while(n--)v|=*a++^*b++;return !v;}
static unsigned be16(const uint8_t *p){return (unsigned)p[0]<<8|p[1];}
static uint64_t be64(const uint8_t *p){uint64_t x=0;for(unsigned i=0;i<8;i++)x=x<<8|p[i];return x;}
static uint64_t le48(const uint8_t *p){uint64_t x=0;for(unsigned i=0;i<6;i++)x|=(uint64_t)p[i]<<(8*i);return x;}
static int parse(const uint8_t *p,size_t n,uint8_t *gtk,unsigned *gi,uint8_t *igtk,unsigned *ii,uint64_t *ipn){
    unsigned seen=0;
    for(size_t i=0;i<n;){
        if(p[i]==221&&(i+1==n||p[i+1]==0)){for(size_t j=i+1;j<n;j++)if(p[j])return 0;break;}
        if(n-i<2||p[i+1]>n-i-2)return 0;
        unsigned len=p[i+1];const uint8_t *v=p+i+2;
        if(p[i]!=221||len<4||v[0]!=0||v[1]!=15||v[2]!=172)return 0;
        if(v[3]==1){
            if((seen&1)||len!=22||(v[4]&0xf8)||v[5]||!(v[4]&3))return 0;
            *gi=v[4]&3;cp(gtk,v+6,16);seen|=1;
        }else if(v[3]==9){
            if((seen&2)||len!=28||v[5]||(v[4]!=4&&v[4]!=5))return 0;
            *ii=v[4];*ipn=le48(v+6);cp(igtk,v+12,16);seen|=2;
        }else return 0;
        i+=len+2;
    }
    return seen==3;
}
size_t wifi_wpa3_group_rekey(wifi_wpa3_link *l,const uint8_t *in,size_t n,uint8_t *out,size_t cap){
    if(!l||!l->active||l->pending.state||!l->data.ready||!l->data.group.valid||!l->bip.valid||!in||!out||out==in||n<123||n>619||cap<99||
       in[0]<1||in[0]>3||in[1]!=3||in[4]!=2||be16(in+2)!=n-4||be16(in+97)!=n-99||be16(in+5)!=0x1380||
       (be16(in+7)!=0&&be16(in+7)!=16)||in[71]||in[72])return 0;
    uint64_t r=be64(in+9);if(r<l->rekey_replay)return 0;
    uint8_t body[619],tag[16],plain[512],gtk[16],igtk[16];unsigned gi=0,ii=0;uint64_t ipn=0;size_t result=0;
    cp(body,in,n);wifi_secure_zero(body+81,16);
    if(!wifi_aes_cmac(l->kck,body,n,tag)||!eq(tag,in+81,16))goto end;
    if(r==l->rekey_replay){
        if(!l->group_seen||!eq(tag,l->last_group_mic,16))goto end;
    }else{
        if(!wifi_aes_unwrap(l->kek,in+99,n-99,plain,sizeof plain)||!parse(plain,n-107,gtk,&gi,igtk,&ii,&ipn))goto end;
        /* Never reset counters for an unchanged key, or accept a key under a
         * different index. Require a new association for unsupported changes. */
        unsigned sameg=eq(gtk,l->data.group.key,16),samei=eq(igtk,l->bip.key,16);
        if((sameg&&gi!=l->data.group.index)||(samei&&ii!=l->bip.keyid))goto end;
        if(!sameg&&!wifi_ccmp_install(&l->data.group,gtk,gi,le48(in+65)))goto end;
        if(!samei&&!wifi_bip_install(&l->bip,igtk,ii,ipn)){wifi_wpa3_link_clear(l);goto end;}
        if(sameg&&le48(in+65)>l->data.group.rx_pn)l->data.group.rx_pn=le48(in+65);
        if(samei&&ipn>l->bip.ipn)l->bip.ipn=ipn;
        l->rekey_replay=r;l->group_seen=1;l->pairwise_seen=0;cp(l->last_group_mic,tag,16);
    }
    wifi_secure_zero(out,99);out[0]=in[0];out[1]=3;out[3]=95;out[4]=2;out[5]=3;cp(out+9,in+9,8);
    if(wifi_aes_cmac(l->kck,out,99,tag)){cp(out+81,tag,16);result=99;}
end:
    wifi_secure_zero(body,sizeof body);wifi_secure_zero(tag,16);wifi_secure_zero(plain,sizeof plain);
    wifi_secure_zero(gtk,16);wifi_secure_zero(igtk,16);return result;
}
