#include "wifi_sae_auth.h"
#include "wifi_crypto.h"
#define SAE_ALG 3
#define SAE_H2E_STATUS 126
#define SAE_TOKEN_STATUS 76
#define SAE_TOKEN_EXT 93
static unsigned le16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static void header(uint8_t *p,unsigned trans,unsigned status){p[0]=SAE_ALG;p[1]=0;p[2]=trans;p[3]=0;p[4]=status;p[5]=0;}
void wifi_sae_auth_clear(wifi_sae_auth *a){if(a){wifi_sae_abort(&a->session);wifi_secure_zero(a,sizeof *a);}}
int wifi_sae_auth_start(wifi_sae_auth *a,unsigned h2e,const uint8_t *ssid,size_t sn,const uint8_t *pw,size_t pn,const uint8_t *own,const uint8_t *peer){
    if(!a||h2e>1||!pn||pn>63||a->session.state)return 0;
    wifi_sae_auth_clear(a);a->h2e=h2e;
    return h2e?wifi_sae_native_h2e_start(&a->session,&a->crypto,ssid,sn,pw,pn,own,peer):
        wifi_sae_native_start(&a->session,&a->crypto,pw,pn,own,peer);
}
static size_t cache_commit(wifi_sae_auth *a){
    uint8_t commit[98];if(wifi_sae_commit(&a->session,commit,sizeof commit)!=98)return 0;
    header(a->cached,1,a->h2e?SAE_H2E_STATUS:0);
    size_t off=6;
    if(!a->h2e&&a->token_len){
        cp(a->cached+off,commit,2);off+=2;cp(a->cached+off,a->token,a->token_len);off+=a->token_len;cp(a->cached+off,commit+2,96);off+=96;
    }else{
        cp(a->cached+off,commit,98);off+=98;
        if(a->h2e&&a->token_len){a->cached[off++]=255;a->cached[off++]=(uint8_t)(1+a->token_len);a->cached[off++]=SAE_TOKEN_EXT;cp(a->cached+off,a->token,a->token_len);off+=a->token_len;}
    }
    a->cached_len=off;wifi_secure_zero(commit,sizeof commit);return off;
}
static size_t emit(wifi_sae_auth *a,uint8_t *out,size_t cap){if(!out||!a->cached_len||cap<a->cached_len)return 0;cp(out,a->cached,a->cached_len);return a->cached_len;}
size_t wifi_sae_auth_initial(wifi_sae_auth *a,uint8_t *out,size_t cap){
    if(!a||a->session.state!=1||a->cached_len||cap<104||!out||!cache_commit(a))return 0;
    return emit(a,out,cap);
}
size_t wifi_sae_auth_retry(wifi_sae_auth *a,uint8_t *out,size_t cap){
    if(!a||!a->cached_len||(a->session.state!=1&&a->session.state!=3)||!out||cap<a->cached_len)return 0;
    if(a->retries>=3){wifi_sae_auth_clear(a);return 0;}
    a->retries++;return emit(a,out,cap);
}
size_t wifi_sae_auth_rx(wifi_sae_auth *a,const uint8_t *p,size_t n,uint8_t *out,size_t cap){
    if(!a||!p||n<6||le16(p)!=SAE_ALG||!a->cached_len)return 0;
    unsigned tr=le16(p+2),st=le16(p+4);p+=6;n-=6;
    if(a->session.state==1&&tr==1&&st==SAE_TOKEN_STATUS){
        if(n<3||le16(p)!=19)return 0;
        p+=2;n-=2;
        if(a->h2e){if(n<4||p[0]!=255||p[1]+2u!=n||p[2]!=SAE_TOKEN_EXT)return 0;p+=3;n-=3;}
        if(!n||n>254||!out||cap<104+n+(a->h2e?3:0))return 0;
        if(a->challenges>=2){wifi_sae_auth_clear(a);return 0;}
        a->challenges++;cp(a->token,p,n);a->token_len=n;a->retries=0;
        if(!cache_commit(a)){wifi_sae_auth_clear(a);return 0;}return emit(a,out,cap);
    }
    if(a->session.state==1&&tr==1&&st==(a->h2e?SAE_H2E_STATUS:0)){
        if(n!=98||!out||cap<40||!wifi_sae_receive_commit(&a->session,p,n))return 0;
        header(a->cached,2,0);
        if(wifi_sae_confirm(&a->session,a->cached+6,34)!=34){wifi_sae_auth_clear(a);return 0;}
        a->cached_len=40;a->retries=0;wifi_secure_zero(a->token,sizeof a->token);a->token_len=0;
        return emit(a,out,cap);
    }
    if(a->session.state==3&&tr==1&&st==(a->h2e?SAE_H2E_STATUS:0)&&n==98&&le16(p)==19){
        unsigned diff=0;for(unsigned i=0;i<96;i++)diff|=p[2+i]^a->session.peer[i];
        if(!diff)return wifi_sae_auth_retry(a,out,cap);return 0;
    }
    if(a->session.state==3&&tr==2&&st==0&&n==34){
        if(!wifi_sae_receive_confirm(&a->session,p,n)){wifi_sae_auth_clear(a);return 0;}
        wifi_secure_zero(a->cached,sizeof a->cached);a->cached_len=0;
    }
    return 0;
}
