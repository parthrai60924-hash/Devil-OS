#include "wifi_sae_session.h"
#include "wifi_sae_keys.h"
#include "wifi_p256_validate.h"
#include "wifi_crypto.h"
static void cp(uint8_t *d,const uint8_t *s,size_t n){while(n--)*d++=*s++;}
static int same(const uint8_t *a,const uint8_t *b,size_t n){unsigned v=0;while(n--)v|=*a++^*b++;return !v;}
void wifi_sae_abort(wifi_sae_session *s){
    if(!s)return;
    if(s->backend&&s->backend->clear)s->backend->clear(s->ctx);
    wifi_secure_zero(s,sizeof *s);
}
int wifi_sae_start(wifi_sae_session *s,const wifi_sae_backend *b,void *ctx,const uint8_t *pw,size_t n,const uint8_t *own,const uint8_t *peer){
    if(!s||s->state||s->backend||!b||!b->prepare||!b->derive||!b->clear||!ctx||!pw||!n||n>63||
       !own||!peer||(own[0]&1)||(peer[0]&1)||same(own,peer,6))return 0;
    s->backend=b;s->ctx=ctx;cp(s->own_mac,own,6);cp(s->peer_mac,peer,6);
    if(!b->prepare(ctx,pw,n,own,peer,s->own)||!wifi_sae19_commit_valid(s->own)){
        wifi_sae_abort(s);return 0;
    }
    s->state=1;return 1;
}
size_t wifi_sae_commit(const wifi_sae_session *s,uint8_t *out,size_t cap){
    if(!s||s->state!=1||!out||cap<98)return 0;
    out[0]=19;out[1]=0;cp(out+2,s->own,96);return 98;
}
int wifi_sae_receive_commit(wifi_sae_session *s,const uint8_t *p,size_t n){
    if(!s||s->state!=1||!p||n!=98||p[0]!=19||p[1]||
       !wifi_sae19_commit_valid(p+2)||same(s->own,p+2,96))return 0;
    uint8_t x[32],sum[32];cp(s->peer,p+2,96);
    int ok=s->backend->derive(s->ctx,s->peer,x,sum)&&wifi_sae19_keys(x,sum,s->kck,s->pmk,s->pmkid);
    wifi_secure_zero(x,32);wifi_secure_zero(sum,32);
    if(!ok){wifi_sae_abort(s);return 0;}
    s->backend->clear(s->ctx);s->backend=0;s->ctx=0;
    s->state=2;return 1;
}
size_t wifi_sae_confirm(wifi_sae_session *s,uint8_t *out,size_t cap){
    if(!s||s->state!=2||!out||cap<34)return 0;
    out[0]=1;out[1]=0;wifi_sae19_confirm(s->kck,1,s->own,s->peer,out+2);
    s->state=3;return 34;
}
int wifi_sae_receive_confirm(wifi_sae_session *s,const uint8_t *p,size_t n){
    if(!s||s->state!=3||!p||n!=34)return 0;
    unsigned count=p[0]|(unsigned)p[1]<<8;
    if(count!=1||!wifi_sae19_check_confirm(s->kck,(uint16_t)count,s->peer,s->own,p+2)){
        wifi_sae_abort(s);return 0;
    }
    wifi_secure_zero(s->kck,32);s->state=4;return 1;
}
int wifi_sae_export(wifi_sae_session *s,uint8_t pmk[32],uint8_t id[16]){
    if(!s||s->state!=4||!pmk||!id)return 0;
    cp(pmk,s->pmk,32);cp(id,s->pmkid,16);wifi_sae_abort(s);return 1;
}
