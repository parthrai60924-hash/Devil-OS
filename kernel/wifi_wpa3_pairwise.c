#include "wifi_wpa3_pairwise.h"
#include "wifi_crypto.h"
#include "wifi_aes.h"
#include "random.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,size_t n){unsigned d=0;while(n--)d|=*a++^*b++;return !d;}
static unsigned be16(const uint8_t *p){return (unsigned)p[0]<<8|p[1];}
static uint64_t be64(const uint8_t *p){uint64_t x=0;for(unsigned i=0;i<8;i++)x=x<<8|p[i];return x;}
static int valid_keys(const wifi_wpa3_link *l,const wifi_wpa3 *w){
    return !eq(l->data.pairwise.key,w->ptk+32,16)&&
       (!eq(l->data.group.key,w->gtk,16)||l->data.group.index==w->gtk_id)&&
       (!eq(l->bip.key,w->igtk,16)||l->bip.keyid==w->igtk_id);
}
static size_t repeat_m4(wifi_wpa3_link *l,const uint8_t *p,size_t n,uint8_t *out,size_t cap){
    if(!l->pairwise_seen||be64(p+9)!=l->rekey_replay||!eq(p+81,l->last_pairwise_mic,16)||cap<99)return 0;
    uint8_t msg[619],tag[16];size_t result=0;cp(msg,p,n);wifi_secure_zero(msg+81,16);
    if(wifi_aes_cmac(l->kck,msg,n,tag)&&eq(tag,p+81,16)){
        wifi_secure_zero(out,99);out[0]=p[0];out[1]=3;out[3]=95;out[4]=2;out[5]=3;out[6]=8;cp(out+9,p+9,8);
        if(wifi_aes_cmac(l->kck,out,99,tag)){cp(out+81,tag,16);result=99;}
    }
    wifi_secure_zero(msg,sizeof msg);wifi_secure_zero(tag,16);return result;
}
size_t wifi_wpa3_pairwise_rx(wifi_wpa3_link *l,const uint8_t *p,size_t n,uint8_t *out,size_t cap){
    if(!l||!l->active||!l->pmk_valid||!l->data.ready||!p||!out||p==out||n<99||n>619||
       p[0]<1||p[0]>3||p[1]!=3||p[4]!=2||be16(p+2)!=n-4||be16(p+97)!=n-99||be16(p+7)!=16)return 0;
    unsigned flags=be16(p+5);uint64_t replay=be64(p+9);wifi_wpa3 *w=&l->pending;
    if(!w->state&&flags==0x13c8)return repeat_m4(l,p,n,out,cap);
    if(replay<=l->rekey_replay)return 0;
    if(!w->state){
        if(flags!=0x0088||cap<127||(n!=99&&n!=121))return 0;
        wifi_wpa3_clear(w);w->ap_spp=l->ap_spp;w->local_spp=l->local_spp;cp(w->pmk,l->pmk,32);cp(w->pmkid,l->pmkid,16);
        cp(w->sta,l->data.station.mac,6);cp(w->ap,l->data.station.ap,6);
        if(!random_bytes(w->snonce,32)||eq(w->snonce,l->previous_snonce,32)||eq(w->snonce,p+17,32)){
            wifi_wpa3_clear(w);return 0;
        }
        unsigned nz=0;for(unsigned i=0;i<32;i++)nz|=w->snonce[i];
        if(!nz){wifi_wpa3_clear(w);return 0;}
        w->state=1;w->pmk_valid=1;
        size_t result=wifi_wpa3_step(w,p,n,out,cap);
        if(!result)wifi_wpa3_clear(w);
        return result;
    }
    size_t result=wifi_wpa3_step(w,p,n,out,cap);
    if(result&&w->state==3&&!valid_keys(l,w)){
        wifi_secure_zero(out,result);wifi_wpa3_link_clear(l);return 0;
    }
    return result;
}
int wifi_wpa3_pairwise_commit(wifi_wpa3_link *l,int sent){
    if(!l||!l->active||!sent||l->pending.state!=3)return 0;
    wifi_wpa3 *w=&l->pending;
    if(w->replay<=l->rekey_replay||!valid_keys(l,w)){wifi_wpa3_link_clear(l);return 0;}
    if(!wifi_ccmp_install(&l->data.pairwise,w->ptk+32,0,0)||!wifi_ccmp_install(&l->management,w->ptk+32,0,0)){
        wifi_wpa3_link_clear(l);return 0;
    }
    if(eq(l->data.group.key,w->gtk,16)){
        if(w->group_rsc>l->data.group.rx_pn)l->data.group.rx_pn=w->group_rsc;
    }else if(!wifi_ccmp_install(&l->data.group,w->gtk,w->gtk_id,w->group_rsc)){wifi_wpa3_link_clear(l);return 0;}
    if(eq(l->bip.key,w->igtk,16)){
        if(w->ipn>l->bip.ipn)l->bip.ipn=w->ipn;
    }else if(!wifi_bip_install(&l->bip,w->igtk,w->igtk_id,w->ipn)){wifi_wpa3_link_clear(l);return 0;}
    wifi_frag_clear(&l->data.fragments);
    cp(l->kck,w->ptk,16);cp(l->kek,w->ptk+16,16);cp(l->last_pairwise_mic,w->last_m3,16);
    cp(l->previous_snonce,w->snonce,32);l->rekey_replay=w->replay;l->pairwise_seen=1;l->group_seen=0;
    wifi_wpa3_clear(w);return 1;
}
