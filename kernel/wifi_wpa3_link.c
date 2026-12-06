#include "wifi_wpa3_link.h"
#include "wifi_crypto.h"
static int eq(const uint8_t *a,const uint8_t *b,unsigned n){unsigned d=0;while(n--)d|=*a++^*b++;return !d;}
void wifi_wpa3_link_clear(wifi_wpa3_link *l){if(l)wifi_secure_zero(l,sizeof *l);}
int wifi_wpa3_link_activate(wifi_wpa3_link *l,wifi_wpa3 *w,int sent){
    if(!l||!w||!sent||w->state!=3||l->active||l->data.ready||l->data.group.valid||
       l->data.pairwise.valid||l->management.valid||l->bip.valid||
       l->data.station.state!=WIFI_KEY_WAIT||!eq(l->data.station.mac,w->sta,6)||
       !eq(l->data.station.ap,w->ap,6)||!w->gtk_id)return 0;
    if(!wifi_ccmp_install(&l->data.pairwise,w->ptk+32,0,0)||
       !wifi_ccmp_install(&l->data.group,w->gtk,w->gtk_id,w->group_rsc)||
       !wifi_ccmp_install(&l->management,w->ptk+32,0,0)||
       !wifi_bip_install(&l->bip,w->igtk,w->igtk_id,w->ipn)){
        wifi_ccmp_clear(&l->data.pairwise);wifi_ccmp_clear(&l->data.group);
        wifi_ccmp_clear(&l->management);wifi_bip_clear(&l->bip);return 0;
    }
    for(unsigned i=0;i<16;i++){l->kck[i]=w->ptk[i];l->kek[i]=w->ptk[16+i];}
    l->rekey_replay=w->replay;
    if(w->pmk_valid){
        for(unsigned i=0;i<32;i++){l->pmk[i]=w->pmk[i];l->previous_snonce[i]=w->snonce[i];}
        for(unsigned i=0;i<16;i++){l->pmkid[i]=w->pmkid[i];l->last_pairwise_mic[i]=w->last_m3[i];}
        l->pmk_valid=1;l->pairwise_seen=1;
    }
    l->ap_spp=w->ap_spp;l->local_spp=w->local_spp;
    wifi_wpa3_clear(w);l->active=1;l->data.ready=1;return 1;
}
/* Only deauth/disassoc. Returns 1 on authenticated disconnect; all other
 * traffic, including unprotected disconnects, is ignored by this path.
 * SA Query and protected action frames are not implemented. */
int wifi_wpa3_link_management(wifi_wpa3_link *l,const uint8_t *p,size_t n){
    if(!l||!l->active||!p||n<24||(p[0]!=0xc0&&p[0]!=0xa0)||
       !eq(p+10,l->data.station.ap,6)||!eq(p+16,l->data.station.ap,6))return 0;
    int ok=0;
    if(p[4]&1)ok=wifi_bip_verify(&l->bip,p,n,l->data.station.ap);
    else if(eq(p+4,l->data.station.mac,6)){
        uint8_t plain[26];ok=wifi_ccmp_mgmt_open(&l->management,p,n,plain,sizeof plain)==26;
        wifi_secure_zero(plain,sizeof plain);
    }
    if(ok)wifi_wpa3_link_clear(l);
    return ok;
}
