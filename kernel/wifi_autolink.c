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

#include "wifi_crypto.h"
static int discovery_equal(const uint8_t *a,const uint8_t *b,size_t n){
    unsigned d=0;while(n--)d|=*a++^*b++;return !d;
}
static int discovery_quiet(wifi_discovery *d){
    if((d->link.running||d->link.attached)&&!wifi_autolink_stop(&d->link))goto fault;
    if(d->radio&&!ar9285_transport_stop(d->radio))goto fault;
    d->scan=(wifi_transport){0};return 1;
fault:
    d->state=WIFI_DISCOVERY_FAULT;return 0;
}
int wifi_discovery_stop(wifi_discovery *d){
    if(!d||!discovery_quiet(d))return 0;
    wifi_secure_zero(d,sizeof *d);return 1;
}
int wifi_discovery_start(wifi_discovery *d,wifi_channel_config config,void *ctx,
    const uint8_t mac[6],const uint8_t *ssid,size_t sn,unsigned h2e,
    const uint8_t *pw,size_t pn){
    if(!d||d->state!=WIFI_DISCOVERY_OFF||!config||!mac||!ssid||!sn||sn>32||
       !pw||!pn||pn>63||h2e>1||(mac[0]&1))return 0;
    unsigned v=0;for(unsigned i=0;i<6;i++)v|=mac[i];if(!v)return 0;
    wifi_secure_zero(d,sizeof *d);d->config=config;d->ctx=ctx;
    for(unsigned i=0;i<6;i++)d->mac[i]=mac[i];
    for(size_t i=0;i<sn;i++)d->ssid[i]=ssid[i];
    d->ssid_len=sn;d->password=pw;d->password_len=pn;d->h2e=h2e;
    d->state=WIFI_DISCOVERY_NEXT;return 1;
}
void wifi_discovery_poll(wifi_discovery *d,uint64_t now){
    if(!d)return;
    switch(d->state){
    case WIFI_DISCOVERY_LINK:
        wifi_autolink_poll(&d->link,now);
        if(d->link.running)return;
        if(!discovery_quiet(d))return;
        d->state=WIFI_DISCOVERY_NEXT;return;
    case WIFI_DISCOVERY_WAIT:
        if(now<d->deadline)return;
        d->channel=0;d->state=WIFI_DISCOVERY_NEXT;return;
    case WIFI_DISCOVERY_NEXT:
        if(!discovery_quiet(d))return;
        while(++d->channel<=13){
            const ar9285_init_config *c=d->config(d->ctx,d->channel);
            unsigned bit=1u<<(d->channel-1);
            if(!c||!c->transport||!c->transport->engine||!c->policy||!c->legacy||
               c->legacy->channel!=d->channel||
               !(c->policy->board_channels&c->policy->local_channels&bit)||
               (c->policy->passive_channels&bit))continue;
            if(d->radio&&d->radio!=c->transport){d->state=WIFI_DISCOVERY_FAULT;return;}
            d->radio=c->transport;
            if(!ar9285_switch_channel(c,d->channel,&d->result,&d->scan)){
                if(!discovery_quiet(d))return;
                continue;
            }
            d->deadline=now+350;d->state=WIFI_DISCOVERY_LISTEN;return;
        }
        d->state=WIFI_DISCOVERY_WAIT;d->deadline=now+1000;return;
    case WIFI_DISCOVERY_LISTEN:
        if(!d->radio->active||now>=d->deadline){
            if(discovery_quiet(d))d->state=WIFI_DISCOVERY_NEXT;
            return;
        }
        for(unsigned i=0;i<32;i++){
            size_t n=d->scan.rx(d->scan.ctx,d->frame,sizeof d->frame);
            if(!n||n>sizeof d->frame)break;
            wifi_bss b;
            if(!wifi_parse_beacon(d->frame,n,&b)||b.channel!=d->channel||
               b.ssid_length!=d->ssid_len||!discovery_equal((const uint8_t *)b.ssid,d->ssid,d->ssid_len)||
               !b.privacy||!b.sae_advertised||!b.pmf_required||!b.pmf_capable)continue;
            /* Already calibrated on this channel; transfer transport ownership
             * to the manager rather than reset the radio again. */
            d->link.radio=d->radio;d->link.running=1;d->link.attached=0;
            if(wifi_mgr_start(&d->link.manager,&d->scan,d->mac,d->frame,n,
                d->h2e,d->password,d->password_len,now)){
                d->scan=(wifi_transport){0};
                d->state=WIFI_DISCOVERY_LINK;return;
            }
            if(discovery_quiet(d))d->state=WIFI_DISCOVERY_NEXT;
            return;
        }
        return;
    default:return;
    }
}

int wifi_roam_prepare(wifi_autolink *old,wifi_autolink *candidate,
    const ar9285_init_config *c,ar9285_init_result *s,const uint8_t mac[6],
    const uint8_t *beacon,size_t n,unsigned h2e,const uint8_t *pw,size_t pn,uint64_t now){
    wifi_bss b;
    if(!old||!candidate||old==candidate||!old->running||!old->attached||
       !old->radio||!old->radio->active||wifi_mgr_state(&old->manager)!=WIFI_MGR_CONNECTED||
       candidate->running||candidate->attached||!c||!c->transport||
       c->transport==old->radio||!c->transport->engine||
       c->transport->engine==old->radio->engine||!mac||
       !wifi_parse_beacon(beacon,n,&b))return 0;
    const wifi_station *sta=&old->manager.sta.link.data.station;
    if(discovery_equal(mac,sta->mac,6)||discovery_equal(b.bssid,sta->ap,6)||
       b.ssid_length!=sta->ssid_len||
       !discovery_equal((const uint8_t *)b.ssid,(const uint8_t *)sta->ssid,sta->ssid_len))return 0;
    return wifi_autolink_connect(candidate,c,s,mac,beacon,n,h2e,pw,pn,now);
}
int wifi_roam_poll(wifi_autolink *old,wifi_autolink *candidate,uint64_t now){
    if(!old||!candidate||old==candidate||!old->attached||!candidate->running||
       candidate->attached||!candidate->radio||candidate->radio==old->radio)return -1;
    /* Do not call autolink_poll on candidate: the old station owns network I/O. */
    if(!candidate->radio->active){(void)wifi_autolink_stop(candidate);return -1;}
    wifi_mgr_poll(&candidate->manager,now);
    unsigned state=wifi_mgr_state(&candidate->manager);
    if(state==WIFI_MGR_FAILED||state==WIFI_MGR_IDLE||!candidate->radio->active){
        (void)wifi_autolink_stop(candidate);return -1;
    }
    if(state!=WIFI_MGR_CONNECTED)return 0;
    if(!network_wifi_handover(&old->manager,&candidate->manager)){
        (void)wifi_autolink_stop(candidate);return -1;
    }
    old->attached=0;candidate->attached=1;
    return wifi_autolink_stop(old)?1:-2;
}
