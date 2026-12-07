#include <assert.h>
#include <string.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include "wifi_mgr.h"
#include "wifi_aes.h"

/* Simulated access point only. No radio, no real router: this checks the
 * manager's timers, retransmission and state handling against a software peer
 * built from the same protocol components. */
int random_bytes(void *p,size_t n){return RAND_bytes(p,(int)n)==1;}

static const uint8_t sta[]={2,0,0,0,0,1},ap[]={2,0,0,0,0,2},src[]={2,0,0,0,0,9};
static const uint8_t pw[]="test-password",ssid[]="TEST";
static const uint8_t rsn[]={48,26,1,0,0,15,172,4,1,0,0,15,172,4,1,0,0,15,172,8,192,0,0,0,0,15,172,6};
static const uint8_t snap6[]={0xaa,0xaa,3,0,0,0},snap8[]={0xaa,0xaa,3,0,0,0,0x88,0x8e};

typedef struct{uint8_t q[8][800];size_t ql[8];unsigned qh,qt;uint8_t log[32][800];size_t ll[32];unsigned ln,lr,fail_tx;}sim;
static int s_tx(void *c,const uint8_t *f,size_t n){sim *s=c;if(s->fail_tx){s->fail_tx--;return 0;}assert(n<=800&&s->ln<32);memcpy(s->log[s->ln],f,n);s->ll[s->ln++]=n;return 1;}
static size_t s_rx(void *c,uint8_t *b,size_t cap){sim *s=c;if(s->qh==s->qt)return 0;size_t n=s->ql[s->qh%8];assert(n<=cap);memcpy(b,s->q[s->qh%8],n);s->qh++;return n;}
static void put(sim *s,const uint8_t *f,size_t n){assert(n<=800&&s->qt-s->qh<8);memcpy(s->q[s->qt%8],f,n);s->ql[s->qt%8]=n;s->qt++;}
static const uint8_t *take(sim *s,size_t *n){assert(s->lr<s->ln);*n=s->ll[s->lr];return s->log[s->lr++];}
static unsigned pending(const sim *s){return s->ln-s->lr;}

typedef struct{wifi_mgr m;sim s;uint64_t t;wifi_sae_auth peer;wifi_ccmp apd,apm;uint8_t in[800];}rig;
static rig R;

static void hdr(uint8_t *p,unsigned type,unsigned ds){memset(p,0,24);p[0]=type;p[1]=ds;memcpy(p+4,sta,6);memcpy(p+10,ap,6);memcpy(p+16,ap,6);}
static void m1(uint8_t p[99],unsigned counter,unsigned seed){
    memset(p,0,99);p[0]=2;p[1]=3;p[3]=95;p[4]=2;p[6]=0x88;p[8]=16;p[16]=counter;
    for(unsigned i=0;i<32;i++)p[17+i]=seed+i;
}
static void m3(uint8_t f[195],const wifi_wpa3 *w,unsigned counter){
    uint8_t p[88]={0};memcpy(p,rsn,28);p[28]=221;p[29]=22;p[31]=15;p[32]=172;p[33]=1;p[34]=1;
    p[52]=221;p[53]=28;p[55]=15;p[56]=172;p[57]=9;p[58]=4;p[60]=1;
    for(unsigned i=0;i<16;i++){p[36+i]=96+i;p[66+i]=112+i;}p[82]=221;
    memset(f,0,195);f[0]=2;f[1]=3;f[3]=191;f[4]=2;f[5]=0x13;f[6]=0xc8;f[8]=16;f[16]=counter;memcpy(f+17,w->anonce,32);f[98]=96;
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();int a=0,b=0;
    assert(c&&EVP_EncryptInit_ex(c,EVP_aes_128_wrap(),0,w->ptk+16,0)&&EVP_EncryptUpdate(c,f+99,&a,p,88)&&EVP_EncryptFinal_ex(c,f+99+a,&b)&&a+b==96);
    EVP_CIPHER_CTX_free(c);assert(wifi_aes_cmac(w->ptk,f,195,f+81));
}
static void group_request(uint8_t f[163],const wifi_wpa3_link *l,unsigned replay){
    uint8_t p[56]={221,22,0,15,172,1,2,0};
    p[24]=221;p[25]=28;p[26]=0;p[27]=15;p[28]=172;p[29]=9;p[30]=5;p[32]=3;
    for(unsigned i=0;i<16;i++){p[8+i]=i+80;p[38+i]=i+100;}p[54]=221;
    memset(f,0,163);f[0]=2;f[1]=3;f[3]=159;f[4]=2;f[5]=0x13;f[6]=0x80;f[16]=replay;f[65]=2;f[98]=64;
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();int a=0,b=0;
    assert(c&&EVP_EncryptInit_ex(c,EVP_aes_128_wrap(),0,l->kek,0)&&EVP_EncryptUpdate(c,f+99,&a,p,56)&&EVP_EncryptFinal_ex(c,f+99+a,&b)&&a+b==64);
    EVP_CIPHER_CTX_free(c);assert(wifi_aes_cmac(l->kck,f,163,f+81));
}

static void rig_start(rig *r){
    memset(r,0,sizeof *r);
    uint8_t beacon[80]={0};
    beacon[0]=0x80;memcpy(beacon+16,ap,6);beacon[34]=16;beacon[36]=0;beacon[37]=4;memcpy(beacon+38,ssid,4);
    beacon[42]=3;beacon[43]=1;beacon[44]=1;memcpy(beacon+45,rsn,28);beacon[73]=244;beacon[74]=1;beacon[75]=0x20;
    wifi_transport t={&r->s,s_tx,s_rx,0,0};
    assert(wifi_mgr_start(&r->m,&t,sta,beacon,76,1,pw,sizeof pw-1,0));
    assert(wifi_mgr_state(&r->m)==WIFI_MGR_AUTH);
    assert(wifi_sae_auth_start(&r->peer,1,ssid,4,pw,sizeof pw-1,ap,sta));
}
/* SAE exchange; ends with the association request sent (or the manager failed). */
static void rig_auth(rig *r,int lose_first,int tamper){
    size_t n;const uint8_t *f=take(&r->s,&n);assert(n==128&&f[0]==0xb0&&!(f[1]&8));
    if(lose_first){
        wifi_mgr_poll(&r->m,299);assert(!pending(&r->s)&&wifi_mgr_state(&r->m)==WIFI_MGR_AUTH);
        r->t=300;wifi_mgr_poll(&r->m,r->t);f=take(&r->s,&n);assert(n==128&&(f[1]&8));
    }
    uint8_t confirm[400],reply[400];
    hdr(r->in,0xb0,0);
    assert(wifi_sae_auth_initial(&r->peer,r->in+24,sizeof r->in-24)==104);
    assert(wifi_sae_auth_rx(&r->peer,f+24,104,confirm,sizeof confirm)==40);
    put(&r->s,r->in,128);wifi_mgr_poll(&r->m,r->t);
    f=take(&r->s,&n);assert(n==64&&f[0]==0xb0);
    assert(!wifi_sae_auth_rx(&r->peer,f+24,40,reply,sizeof reply)&&r->peer.session.state==4);
    memcpy(r->in+24,confirm,40);if(tamper)r->in[34]^=1;
    put(&r->s,r->in,64);wifi_mgr_poll(&r->m,r->t);
}
/* Association and four-way handshake. fail_m4 = number of M4 transmissions the radio refuses. */
static void rig_keys(rig *r,unsigned fail_m4){
    size_t n;const uint8_t *f=take(&r->s,&n);assert(f[0]==0&&n==77&&wifi_mgr_state(&r->m)==WIFI_MGR_ASSOC);
    hdr(r->in,0x10,0);memset(r->in+24,0,6);r->in[28]=1;r->in[29]=0xc0;
    put(&r->s,r->in,30);wifi_mgr_poll(&r->m,r->t);assert(wifi_mgr_state(&r->m)==WIFI_MGR_KEYS&&!pending(&r->s));
    hdr(r->in,8,2);memcpy(r->in+24,snap8,8);m1(r->in+32,1,32);
    put(&r->s,r->in,131);wifi_mgr_poll(&r->m,r->t);f=take(&r->s,&n);assert(n==159);
    m3(r->in+32,&r->m.sta.handshake,2);
    r->s.fail_tx=fail_m4;
    put(&r->s,r->in,227);wifi_mgr_poll(&r->m,r->t);
    if(fail_m4>=4){
        for(unsigned i=1;i<4;i++){assert(wifi_mgr_state(&r->m)==WIFI_MGR_KEYS&&!pending(&r->s));wifi_mgr_poll(&r->m,r->t+50*i);}
        assert(wifi_mgr_state(&r->m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&r->m)==WIFI_MGR_ERR_TX);return;
    }
    if(fail_m4){
        assert(wifi_mgr_state(&r->m)==WIFI_MGR_KEYS&&!pending(&r->s)&&!r->m.sta.link.active);
        wifi_mgr_poll(&r->m,r->t+49);assert(wifi_mgr_state(&r->m)==WIFI_MGR_KEYS);
        r->t+=50;wifi_mgr_poll(&r->m,r->t);
    }
    assert(wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED&&r->m.sta.link.active);
    f=take(&r->s,&n);assert(n==131&&!pending(&r->s));
    assert(wifi_ccmp_install(&r->apd,r->m.sta.link.data.pairwise.key,0,0));
    assert(wifi_ccmp_install(&r->apm,r->m.sta.link.management.key,0,0));
}
static void rig_connect(rig *r,int lose_first,unsigned fail_m4){rig_start(r);rig_auth(r,lose_first,0);rig_keys(r,fail_m4);}

int main(void){
    rig *r=&R;size_t n;const uint8_t *f;

    /* Bad arguments and a beacon that does not describe a WPA3 network. */
    {
        wifi_mgr m;wifi_transport t={&R.s,s_tx,s_rx,0,0};uint8_t junk[40]={0};
        assert(!wifi_mgr_start(&m,&t,sta,junk,sizeof junk,1,pw,sizeof pw-1,0));
        assert(wifi_mgr_state(&m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&m)==WIFI_MGR_ERR_START);
        assert(!wifi_mgr_start(&m,0,sta,junk,sizeof junk,1,pw,sizeof pw-1,0)&&wifi_mgr_reason(&m)==WIFI_MGR_ERR_BAD_ARGS);
    }

    /* Clean connection, then data in both directions. */
    rig_connect(r,0,0);
    {
        uint8_t eth[60]={0},plain[128],sealed[128],got[128];
        memcpy(eth,ap,6);memcpy(eth+6,sta,6);eth[12]=8;eth[14]=0x45;
        assert(wifi_mgr_send(&r->m,eth,sizeof eth));f=take(&r->s,&n);assert(n==94);
        assert(wifi_ccmp_open(&r->apd,f,n,plain,sizeof plain)==78&&plain[32]==0x45);
        memset(plain,0,24);plain[0]=8;plain[1]=2;memcpy(plain+4,sta,6);memcpy(plain+10,ap,6);memcpy(plain+16,src,6);
        memcpy(plain+24,snap6,6);plain[30]=8;plain[32]=0x46;
        assert(wifi_ccmp_seal(&r->apd,plain,78,sealed,sizeof sealed)==94);
        put(&r->s,sealed,94);wifi_mgr_poll(&r->m,r->t+10);
        assert(wifi_mgr_recv(&r->m,got,sizeof got)==60&&!memcmp(got,sta,6)&&!memcmp(got+6,src,6)&&got[14]==0x46);
        assert(!wifi_mgr_recv(&r->m,got,sizeof got));
        put(&r->s,sealed,94);wifi_mgr_poll(&r->m,r->t+11);assert(!wifi_mgr_recv(&r->m,got,sizeof got)); /* replay dropped */
        assert(wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED);
    }

    /* Group key rotation arrives as EAPOL inside protected data and is answered under the current keys. */
    {
        uint8_t req[163],plain[256],sealed[256],out[256];
        group_request(req,&r->m.sta.link,3);
        memset(plain,0,24);plain[0]=8;plain[1]=2;memcpy(plain+4,sta,6);memcpy(plain+10,ap,6);memcpy(plain+16,ap,6);
        memcpy(plain+24,snap8,8);memcpy(plain+32,req,163);
        n=wifi_ccmp_seal(&r->apd,plain,195,sealed,sizeof sealed);assert(n==211);
        put(&r->s,sealed,n);wifi_mgr_poll(&r->m,r->t+20);
        f=take(&r->s,&n);assert(n==147&&wifi_ccmp_open(&r->apd,f,n,out,sizeof out)==131);
        assert(out[30]==0x88&&out[31]==0x8e&&out[32]==2&&out[33]==3);
        assert(r->m.sta.link.data.group.index==2&&r->m.sta.link.bip.keyid==5);
        {uint8_t got[64];assert(!wifi_mgr_recv(&r->m,got,sizeof got));} /* EAPOL is never handed to the network layer */
    }

    /* Unprotected disconnect is not trusted: SA Query runs and a matching response keeps the link up. */
    {
        uint8_t d[26]={0},p[28],resp[28]={0},enc[44];
        d[0]=0xc0;memcpy(d+4,sta,6);memcpy(d+10,ap,6);memcpy(d+16,ap,6);d[24]=7;
        put(&r->s,d,sizeof d);wifi_mgr_poll(&r->m,1000);
        assert(wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED&&r->m.sa.active&&pending(&r->s)==1);
        f=take(&r->s,&n);assert(n==44&&wifi_ccmp_mgmt_open(&r->apm,f,n,p,sizeof p)==28&&p[24]==8&&p[25]==0);
        resp[0]=0xd0;memcpy(resp+4,sta,6);memcpy(resp+10,ap,6);memcpy(resp+16,ap,6);resp[24]=8;resp[25]=1;resp[26]=p[26];resp[27]=p[27];
        assert(wifi_ccmp_mgmt_seal(&r->apm,resp,28,enc,sizeof enc)==44);
        put(&r->s,enc,44);wifi_mgr_poll(&r->m,1100);
        assert(!r->m.sa.active&&wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED);
        wifi_mgr_poll(&r->m,9000);assert(!pending(&r->s)&&wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED);
    }

    /* Unanswered SA Query: three requests, then the link is dropped. */
    rig_connect(r,0,0);
    {
        uint8_t d[26]={0};d[0]=0xa0;memcpy(d+4,sta,6);memcpy(d+10,ap,6);memcpy(d+16,ap,6);
        put(&r->s,d,sizeof d);wifi_mgr_poll(&r->m,5000);assert(pending(&r->s)==1);take(&r->s,&n);
        wifi_mgr_poll(&r->m,5200);assert(!pending(&r->s));
        wifi_mgr_poll(&r->m,5201);assert(pending(&r->s)==1);take(&r->s,&n);
        wifi_mgr_poll(&r->m,5402);assert(pending(&r->s)==1);take(&r->s,&n);
        wifi_mgr_poll(&r->m,5700);assert(!pending(&r->s)&&wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED);
        wifi_mgr_poll(&r->m,6000);
        assert(wifi_mgr_state(&r->m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&r->m)==WIFI_MGR_ERR_SA_QUERY);
        uint8_t eth[60]={0};assert(!wifi_mgr_send(&r->m,eth,sizeof eth));
    }

    /* Authenticated (protected) deauthentication ends the connection. */
    rig_connect(r,0,0);
    {
        uint8_t fr[42]={0},aad[22]={0},nonce[13]={0},body[2]={3,0};
        fr[0]=0xc0;memcpy(fr+4,sta,6);memcpy(fr+10,ap,6);memcpy(fr+16,ap,6);
        fr[1]=0x40;fr[24]=1;fr[27]=0x20;aad[0]=0xc0;aad[1]=0x40;memcpy(aad+2,fr+4,18);
        nonce[0]=0x10;memcpy(nonce+1,ap,6);nonce[12]=1;
        assert(wifi_ccm_encrypt(r->m.sta.link.management.key,nonce,aad,22,body,2,fr+32,fr+34));
        fr[34]^=1;put(&r->s,fr,sizeof fr);wifi_mgr_poll(&r->m,100);
        assert(wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED); /* tampered copy ignored */
        fr[34]^=1;put(&r->s,fr,sizeof fr);wifi_mgr_poll(&r->m,200);
        assert(wifi_mgr_state(&r->m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&r->m)==WIFI_MGR_ERR_DEAUTH);
    }

    /* Lost first SAE frame and a radio that refuses the first M4: both recover by retry. */
    rig_connect(r,1,1);
    assert(wifi_mgr_state(&r->m)==WIFI_MGR_CONNECTED);

    /* A radio that never accepts M4 fails the connection and keeps no keys. */
    rig_start(r);rig_auth(r,0,0);rig_keys(r,10);
    assert(!r->m.sta.link.active&&!r->m.sta.link.data.ready);

    /* Corrupted SAE confirm is rejected. */
    rig_start(r);rig_auth(r,0,1);
    assert(wifi_mgr_state(&r->m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&r->m)==WIFI_MGR_ERR_REJECTED);

    /* No answer to authentication: three retries (Retry bit set), then timeout. */
    rig_start(r);f=take(&r->s,&n);assert(n==128&&!(f[1]&8));
    for(unsigned i=1;i<=3;i++){
        wifi_mgr_poll(&r->m,300u*i-1);assert(!pending(&r->s));
        wifi_mgr_poll(&r->m,300u*i);assert(pending(&r->s)==1&&wifi_mgr_state(&r->m)==WIFI_MGR_AUTH);
        f=take(&r->s,&n);assert(n==128&&(f[1]&8));
    }
    wifi_mgr_poll(&r->m,1200);
    assert(wifi_mgr_state(&r->m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&r->m)==WIFI_MGR_ERR_TIMEOUT);

    /* No answer to association. */
    rig_start(r);rig_auth(r,0,0);f=take(&r->s,&n);assert(n==77&&wifi_mgr_state(&r->m)==WIFI_MGR_ASSOC);
    for(unsigned i=1;i<=3;i++){
        wifi_mgr_poll(&r->m,300u*i);assert(pending(&r->s)==1);
        f=take(&r->s,&n);assert(n==77&&(f[1]&8));
    }
    wifi_mgr_poll(&r->m,1200);
    assert(wifi_mgr_state(&r->m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&r->m)==WIFI_MGR_ERR_TIMEOUT);

    /* Key exchange that stalls after association times out. */
    rig_start(r);rig_auth(r,0,0);f=take(&r->s,&n);
    hdr(r->in,0x10,0);memset(r->in+24,0,6);r->in[28]=1;r->in[29]=0xc0;
    put(&r->s,r->in,30);wifi_mgr_poll(&r->m,0);assert(wifi_mgr_state(&r->m)==WIFI_MGR_KEYS);
    wifi_mgr_poll(&r->m,2999);assert(wifi_mgr_state(&r->m)==WIFI_MGR_KEYS);
    wifi_mgr_poll(&r->m,3000);assert(wifi_mgr_state(&r->m)==WIFI_MGR_FAILED&&wifi_mgr_reason(&r->m)==WIFI_MGR_ERR_TIMEOUT);

    wifi_mgr_stop(&r->m);
    return 0;
}
