#include "wifi_mgr.h"
#include "wifi_crypto.h"

static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int eq(const uint8_t *a,const uint8_t *b,size_t n){unsigned v=0;while(n--)v|=*a++^*b++;return !v;}
static int xmit(wifi_mgr *m,const uint8_t *f,size_t n){return n&&m->t.tx(m->t.ctx,f,n)!=0;}
static wifi_wpa3_link *link_of(wifi_mgr *m){return &m->sta.link;}

/* Tear everything down and keep only the failure reason. */
static void fail(wifi_mgr *m,unsigned reason){
    wifi_wpa3_station_clear(&m->sta);
    wifi_secure_zero(&m->sa,sizeof m->sa);
    wifi_secure_zero(m->last,sizeof m->last);
    wifi_secure_zero(m->out,sizeof m->out);
    wifi_secure_zero(m->eth,sizeof m->eth);
    wifi_secure_zero(m->body,sizeof m->body);
    wifi_secure_zero(m->rxq,sizeof m->rxq);
    wifi_secure_zero(m->aggregate,sizeof m->aggregate);
    m->aggregate_len=0;m->aggregate_count=m->aggregate_next=0;
    m->rxq_len=0;m->m4_pending=0;m->deadline=m->sa_start=m->sa_next=m->rekey_deadline=0;
    m->state=WIFI_MGR_FAILED;m->reason=reason;
}

unsigned wifi_mgr_state(const wifi_mgr *m){return m?m->state:WIFI_MGR_IDLE;}
unsigned wifi_mgr_reason(const wifi_mgr *m){return m?m->reason:WIFI_MGR_ERR_BAD_ARGS;}
void wifi_mgr_stop(wifi_mgr *m){if(m){wifi_wpa3_station_clear(&m->sta);wifi_secure_zero(m,sizeof *m);}}

int wifi_mgr_start(wifi_mgr *m,const wifi_transport *t,const uint8_t mac[6],const uint8_t *beacon,size_t bn,
                   unsigned h2e,const uint8_t *pw,size_t pn,uint64_t now){
    if(!m)return 0;
    wifi_secure_zero(m,sizeof *m);
    if(!t||!t->tx||!t->rx||!mac||!beacon||!pw||!pn){m->state=WIFI_MGR_FAILED;m->reason=WIFI_MGR_ERR_BAD_ARGS;return 0;}
    m->t=*t;
    if(!wifi_wpa3_station_start(&m->sta,mac,beacon,bn,h2e,pw,pn)){fail(m,WIFI_MGR_ERR_START);return 0;}
    if(m->t.channel&&!m->t.channel(m->t.ctx,link_of(m)->data.station.channel)){fail(m,WIFI_MGR_ERR_CHANNEL);return 0;}
    size_t r=wifi_wpa3_station_initial(&m->sta,m->out,sizeof m->out);
    if(!r||r>sizeof m->last){fail(m,WIFI_MGR_ERR_START);return 0;}
    cp(m->last,m->out,r);m->last_len=r;
    xmit(m,m->out,r); /* a lost first frame is recovered by the retry timer */
    m->state=WIFI_MGR_AUTH;m->tries=1;m->deadline=now+WIFI_MGR_AUTH_TIMEOUT_MS;
    return 1;
}

/* Send the stored M4 and, once the radio accepted it, activate the keys. */
static void try_m4(wifi_mgr *m,uint64_t now){
    m->tries++;
    if(xmit(m,m->last,m->last_len)&&wifi_wpa3_station_m4_sent(&m->sta,1)){
        m->state=WIFI_MGR_CONNECTED;m->m4_pending=0;m->deadline=0;
        wifi_secure_zero(m->last,sizeof m->last);return;
    }
    if(m->tries>=WIFI_MGR_MAX_TRIES){fail(m,WIFI_MGR_ERR_TX);return;}
    m->deadline=now+WIFI_MGR_M4_RETRY_MS;
}

static void handshake_rx(wifi_mgr *m,const uint8_t *in,size_t n,uint64_t now){
    unsigned before=m->sta.phase;
    size_t r=wifi_wpa3_station_rx(&m->sta,in,n,m->out,sizeof m->out);
    unsigned ph=m->sta.phase;
    if(!ph){fail(m,WIFI_MGR_ERR_REJECTED);return;} /* station aborted: bad SAE, bad status, bad key message */
    if(ph!=before){
        m->tries=1;
        if(ph==2){m->state=WIFI_MGR_ASSOC;m->deadline=now+WIFI_MGR_ASSOC_TIMEOUT_MS;}
        else if(ph==3){m->state=WIFI_MGR_KEYS;m->deadline=now+WIFI_MGR_KEYS_TIMEOUT_MS;}
    }
    if(!r)return;
    if(ph==1||ph==2){
        /* Fresh request: restart its retransmission clock. */
        if(r<=sizeof m->last){cp(m->last,m->out,r);m->last_len=r;}
        m->tries=1;m->deadline=now+(ph==1?WIFI_MGR_AUTH_TIMEOUT_MS:WIFI_MGR_ASSOC_TIMEOUT_MS);
        xmit(m,m->out,r);
    }else if(ph==3){
        xmit(m,m->out,r); /* M2; the AP retransmits M1 if it is lost */
    }else if(ph==4&&r<=sizeof m->last){
        cp(m->last,m->out,r);m->last_len=r;
        if(!m->m4_pending){m->m4_pending=1;m->tries=0;}
        m->state=WIFI_MGR_KEYS;
        try_m4(m,now);
    }
}

static void sa_send(wifi_mgr *m,uint64_t now){
    size_t r=wifi_sa_query_request(link_of(m),&m->sa,m->out,sizeof m->out);
    if(r)xmit(m,m->out,r);
    m->sa_next=now+WIFI_MGR_SA_RETRY_MS;
}

static void eapol(wifi_mgr *m,size_t e,uint64_t now){
    wifi_wpa3_link *l=link_of(m);
    const uint8_t *k=m->eth+14;size_t kn=e-14;
    size_t r=wifi_wpa3_group_rekey(l,k,kn,m->body,sizeof m->body);
    int pairwise=0;
    if(!r){r=wifi_wpa3_pairwise_rx(l,k,kn,m->body,sizeof m->body);pairwise=r&&l->pending.state==3;}
    if(r){
        /* Reply goes out under the current keys; a pairwise refresh is only
         * committed after the radio accepted its message 4. */
        cp(m->eth,l->data.station.ap,6);cp(m->eth+6,l->data.station.mac,6);
        m->eth[12]=0x88;m->eth[13]=0x8e;cp(m->eth+14,m->body,r);
        size_t fl=wifi_link_tx(&l->data,m->eth,14+r,m->out,sizeof m->out);
        int sent=fl&&xmit(m,m->out,fl);
        if(pairwise&&sent)wifi_wpa3_pairwise_commit(l,1);
    }
    if(l->pending.state){if(!m->rekey_deadline)m->rekey_deadline=now+WIFI_MGR_REKEY_TIMEOUT_MS;}
    else m->rekey_deadline=0;
}

static void connected_rx(wifi_mgr *m,const uint8_t *in,size_t n,uint64_t now){
    wifi_wpa3_link *l=link_of(m);
    if(n<24)return;
    if(in[0]==0xc0||in[0]==0xa0){
        if(wifi_wpa3_link_management(l,in,n)){fail(m,WIFI_MGR_ERR_DEAUTH);return;}
        /* An unprotected disconnect aimed at us is not trusted, but it may mean
         * the AP lost our association: verify with an SA Query. */
        if(!(in[1]&0x40)&&!(in[4]&1)&&eq(in+4,l->data.station.mac,6)&&eq(in+10,l->data.station.ap,6)&&!m->sa.active){
            m->sa_start=now;sa_send(m,now);
        }
    }else if(in[0]==0xd0){
        int r=wifi_sa_query_receive(l,&m->sa,in,n,m->out,sizeof m->out);
        if(r==2)xmit(m,m->out,44);
    }else if(in[0]==8||in[0]==0x88){
        if(in[0]==0x88&&n>=26&&(in[24]&0x80)){
            unsigned count=0;
            size_t len=wifi_amsdu_decrypt(&l->data,wifi_wpa3_station_spp(&m->sta),3839,in,n,m->aggregate,sizeof m->aggregate,&count);
            if(len){m->aggregate_len=len;m->aggregate_count=count;m->aggregate_next=0;}
            return; /* Never reinterpret failed aggregate as ordinary QoS. */
        }
        size_t e=wifi_link_rx_timed(&l->data,in,n,now,m->eth,sizeof m->eth);
        if(e>=14){
            if(m->eth[12]==0x88&&m->eth[13]==0x8e){if(e>14)eapol(m,e,now);}
            else if(!m->rxq_len&&e<=sizeof m->rxq){cp(m->rxq,m->eth,e);m->rxq_len=e;}
        }
    }
    if(m->state==WIFI_MGR_CONNECTED&&!l->active)fail(m,WIFI_MGR_ERR_REKEY); /* keys were torn down */
}

static void timers(wifi_mgr *m,uint64_t now){
    wifi_wpa3_link *l;
    switch(m->state){
    case WIFI_MGR_AUTH:
    case WIFI_MGR_ASSOC:
        if(now<m->deadline)break;
        if(m->tries>=WIFI_MGR_MAX_TRIES){fail(m,WIFI_MGR_ERR_TIMEOUT);break;}
        {
            size_t r=wifi_wpa3_station_retry(&m->sta,m->out,sizeof m->out);
            if(!r){fail(m,WIFI_MGR_ERR_TIMEOUT);break;}
            m->tries++;xmit(m,m->out,r);
            m->deadline=now+(m->state==WIFI_MGR_AUTH?WIFI_MGR_AUTH_TIMEOUT_MS:WIFI_MGR_ASSOC_TIMEOUT_MS);
        }
        break;
    case WIFI_MGR_KEYS:
        if(now<m->deadline)break;
        if(m->m4_pending)try_m4(m,now);
        else fail(m,WIFI_MGR_ERR_TIMEOUT);
        break;
    case WIFI_MGR_CONNECTED:
        l=link_of(m);
        if(m->sa.active){
            if(now>=m->sa_start+WIFI_MGR_SA_MAX_MS){fail(m,WIFI_MGR_ERR_SA_QUERY);break;}
            if(now>=m->sa_next)sa_send(m,now);
        }
        if(m->rekey_deadline&&now>=m->rekey_deadline){
            if(l->pending.state)fail(m,WIFI_MGR_ERR_REKEY);
            else m->rekey_deadline=0;
        }
        break;
    default:break;
    }
}

void wifi_mgr_poll(wifi_mgr *m,uint64_t now){
    if(!m||m->state==WIFI_MGR_IDLE||m->state==WIFI_MGR_FAILED)return;
    /* Stop pulling while a data frame waits, so nothing is dropped here. */
    for(unsigned i=0;i<32&&!m->rxq_len&&!m->aggregate_len;i++){
        size_t n=m->t.rx(m->t.ctx,m->raw,sizeof m->raw);
        if(!n||n>sizeof m->raw)break;
        if(m->state==WIFI_MGR_CONNECTED)connected_rx(m,m->raw,n,now);
        else handshake_rx(m,m->raw,n,now);
        if(m->state==WIFI_MGR_FAILED)return;
    }
    if(m->t.poll&&!m->t.poll(m->t.ctx,now)){
        fail(m,WIFI_MGR_ERR_TRANSPORT);return;
    }
    timers(m,now);
}

static int fragment_send(void *ctx,const uint8_t *p,size_t n){return xmit(ctx,p,n);}
int wifi_mgr_send(wifi_mgr *m,const uint8_t *eth,size_t n){
    if(!m||m->state!=WIFI_MGR_CONNECTED||!link_of(m)->active||!eth||n<14||n>1514)return 0;
    if(n>1020&&!(eth[12]==0x88&&eth[13]==0x8e))
        return wifi_link_tx_fragments(&link_of(m)->data,eth,n,1024,fragment_send,m);
    size_t fl=wifi_link_tx(&link_of(m)->data,eth,n,m->out,sizeof m->out);
    return fl&&xmit(m,m->out,fl);
}

size_t wifi_mgr_recv(wifi_mgr *m,uint8_t *eth,size_t cap){
    if(!m||!eth||m->state!=WIFI_MGR_CONNECTED)return 0;
    if(m->aggregate_len){
        size_t n=wifi_amsdu_unpack(m->aggregate,m->aggregate_len,m->aggregate_next,eth,cap);
        if(!n)return 0;
        if(++m->aggregate_next==m->aggregate_count){wifi_secure_zero(m->aggregate,sizeof m->aggregate);m->aggregate_len=0;m->aggregate_count=m->aggregate_next=0;}
        return n;
    }
    if(!m->rxq_len||cap<m->rxq_len)return 0;
    size_t n=m->rxq_len;cp(eth,m->rxq,n);wifi_secure_zero(m->rxq,n);m->rxq_len=0;return n;
}

int wifi_mgr_send_qos(wifi_mgr *m,const uint8_t *eth,size_t n,unsigned tid){
    if(!m||m->state!=WIFI_MGR_CONNECTED||!link_of(m)->active||!eth||n<14||n>1514||tid>7)return 0;
    /* Keep EAPOL on the existing non-QoS path. */
    if(eth[12]==0x88&&eth[13]==0x8e)return 0;
    size_t fl=wifi_link_tx_qos(&link_of(m)->data,eth,n,tid,m->out,sizeof m->out);
    return fl&&xmit(m,m->out,fl);
}

unsigned wifi_mgr_send_batch(wifi_mgr *m,const wifi_amsdu_frame *f,unsigned count,unsigned tid){
    if(!m||m->state!=WIFI_MGR_CONNECTED||!link_of(m)->active||!f||!count||count>16||tid>7)return 0;
    unsigned done=0,spp=wifi_wpa3_station_spp(&m->sta);
    while(done<count){
        unsigned k=0;size_t total=0;
        if(spp)for(;done+k<count;k++){
            const wifi_amsdu_frame *a=&f[done+k];
            if(!a->frame||a->len<14||a->len>1514||a->frame[12]<6||!eq(a->frame+6,link_of(m)->data.station.mac,6)||(a->frame[12]==0x88&&a->frame[13]==0x8e))break;
            size_t next=((total+3)&~(size_t)3)+a->len+8;
            if(next>3839)break;
            total=next;
        }
        if(k>=2){
            size_t n=wifi_amsdu_encrypt(&link_of(m)->data,spp,3839,tid,f+done,k,m->out,sizeof m->out);
            if(!n||!xmit(m,m->out,n))break;
            done+=k;
        }else{
            const wifi_amsdu_frame *a=&f[done];
            if(!a->frame||a->len<14||a->len>1514||(a->frame[12]==0x88&&a->frame[13]==0x8e))break;
            if(!(spp?wifi_mgr_send_qos(m,a->frame,a->len,tid):wifi_mgr_send(m,a->frame,a->len)))break;
            done++;
        }
    }
    return done;
}
