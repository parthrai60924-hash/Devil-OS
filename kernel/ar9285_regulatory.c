#include "ar9285_regulatory.h"
int ar9285_power_limit(const ar9285_info *board,const ar9285_power_policy *p,unsigned ch,int requested,int *limit){
    if(!board||!p||!limit||ch<1||ch>13||requested<-128||requested>126||
       p->antenna_gain<0||p->antenna_gain>126||
       (!board->regdomain[0]&&!board->regdomain[1])||
       board->regdomain[0]==UINT16_MAX||board->regdomain[1]==UINT16_MAX||
       p->regdomain[0]!=board->regdomain[0]||p->regdomain[1]!=board->regdomain[1]||
       ((p->board_channels|p->local_channels|p->passive_channels)&0xe000))return 0;
    unsigned bit=1u<<(ch-1);
    if(!(p->board_channels&p->local_channels&bit)||(p->passive_channels&bit))return 0;
    int b=p->board_max[ch-1],e=p->local_eirp[ch-1];
    if(b<-128||b>126||e<-128||e>126)return 0;
    int ceiling=e-p->antenna_gain;
    if(b<ceiling)ceiling=b;
    if(ceiling<-128)return 0;
    *limit=requested<ceiling?requested:ceiling;
    return 1;
}

/* A conservative normalized regulatory database adapter. A channel is
 * accepted only if a rule covers the entire occupied 20 MHz bandwidth.
 * Overlapping rules are intersected rather than selecting a higher limit. */
int ar9285_reg_apply(ar9285_power_policy *p,const ar9285_reg_country *db,unsigned n,
    const char country[2],int indoor){
    if(!p)return 0;
    p->local_channels=0;p->passive_channels=0x1fff;
    for(unsigned i=0;i<13;i++)p->local_eirp[i]=-128;
    if(!db||!country||!n||n>256||(indoor!=0&&indoor!=1)||
       country[0]<'A'||country[0]>'Z'||country[1]<'A'||country[1]>'Z')return 0;
    const ar9285_reg_country *entry=0;
    for(unsigned i=0;i<n;i++){
        if(db[i].country[0]==country[0]&&db[i].country[1]==country[1]){
            if(entry)return 0;
            entry=&db[i];
        }
    }
    if(!entry||!entry->rules||!entry->count||entry->count>128)return 0;
    for(unsigned i=0;i<entry->count;i++){
        const ar9285_reg_rule *r=&entry->rules[i];
        if(r->start_khz>=r->end_khz||!r->max_bw_khz||
           r->eirp<-128||r->eirp>126)return 0;
    }
    for(unsigned ch=1;ch<=13;ch++){
        uint32_t center=2407000u+5000u*ch,low=center-10000u,high=center+10000u;
        int covered=0,deny=0,cap=126;
        for(unsigned i=0;i<entry->count;i++){
            const ar9285_reg_rule *r=&entry->rules[i];
            if(r->end_khz<=low||r->start_khz>=high)continue;
            if(r->start_khz<=low&&r->end_khz>=high&&r->max_bw_khz>=20000)covered=1;
            if(r->eirp<cap)cap=r->eirp;
            if(r->max_bw_khz<20000||
               (r->flags&~AR9285_REG_INDOOR)||
               ((r->flags&AR9285_REG_INDOOR)&&!indoor))deny=1;
        }
        unsigned bit=1u<<(ch-1);
        if(covered){
            p->local_channels|=(uint16_t)bit;
            p->local_eirp[ch-1]=(int16_t)cap;
            if(!deny)p->passive_channels&=(uint16_t)~bit;
        }
    }
    return p->local_channels!=0;
}

#ifdef DEVIL_EMBED_REGDB
#include "verified_regdb.h"
#endif
int ar9285_reg_apply_verified(ar9285_power_policy *p,const char country[2],int indoor){
#ifdef DEVIL_EMBED_REGDB
    return ar9285_reg_apply(p,verified_regdb,VERIFIED_REGDB_COUNT,country,indoor);
#else
    return ar9285_reg_apply(p,0,0,country,indoor);
#endif
}
