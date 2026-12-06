#include "wifi_autolink.h"
#include "network.h"
int wifi_autolink_stop(wifi_autolink *a){
    if(!a)return 0;
    if(a->attached)network_wifi_detach();
    a->attached=0;a->running=0;wifi_mgr_stop(&a->manager);
    return a->radio?ar9285_transport_stop(a->radio):1;
}
int wifi_autolink_start(wifi_autolink *a,ar9285_transport *r,const uint8_t mac[6],
    const uint8_t *beacon,size_t n,unsigned h2e,const uint8_t *pw,size_t pn,uint64_t now){
    wifi_transport t;
    if(!a||!r||a->running||a->attached||!ar9285_transport_start(r,&t))return 0;
    a->radio=r;a->running=1;
    if(!wifi_mgr_start(&a->manager,&t,mac,beacon,n,h2e,pw,pn,now)){
        (void)wifi_autolink_stop(a);return 0;
    }
    return 1;
}
void wifi_autolink_poll(wifi_autolink *a,uint64_t now){
    if(!a||!a->running)return;
    if(!a->radio->active){(void)wifi_autolink_stop(a);return;}
    if(a->attached)network_wifi_poll(now);else wifi_mgr_poll(&a->manager,now);
    unsigned s=wifi_mgr_state(&a->manager);
    if(s==WIFI_MGR_FAILED||s==WIFI_MGR_IDLE||!a->radio->active){
        (void)wifi_autolink_stop(a);return;
    }
    if(!a->attached&&s==WIFI_MGR_CONNECTED)a->attached=network_wifi_attach(&a->manager);
}

/* Reassociate using a fully validated RF configuration, never retune an
 * authenticated association in place. No credentials are retained here. */
int wifi_autolink_connect(wifi_autolink *a,const ar9285_init_config *c,
    ar9285_init_result *s,const uint8_t mac[6],const uint8_t *beacon,size_t n,
    unsigned h2e,const uint8_t *pw,size_t pn,uint64_t now){
    wifi_bss b;wifi_transport t;
    if(!a||!c||!s||!c->transport||!c->policy||!c->legacy||!mac||!pw||
       !pn||pn>63||h2e>1||!wifi_parse_beacon(beacon,n,&b)||
       !b.channel||b.channel>13||!b.privacy||!b.sae_advertised||
       !b.pmf_required||!b.pmf_capable||!b.ssid_length||
       c->legacy->channel!=b.channel||
       (c->ht&&(c->ht->primary!=b.channel||c->ht->secondary)))return 0;
    unsigned bit=1u<<(b.channel-1);
    if(!(c->policy->board_channels&c->policy->local_channels&bit)||
       (c->policy->passive_channels&bit))return 0;
    if((a->running||a->attached)&&!wifi_autolink_stop(a))return 0;
    if(!ar9285_switch_channel(c,b.channel,s,&t))return 0;
    a->radio=c->transport;a->running=1;a->attached=0;
    if(!wifi_mgr_start(&a->manager,&t,mac,beacon,n,h2e,pw,pn,now)){
        (void)wifi_autolink_stop(a);return 0;
    }
    return 1;
}
