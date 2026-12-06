#include "ar9285_init.h"

/* Trusted board ports provide an immutable catalogue. Unknown boards
 * remain disabled: EEPROM identity is not proof of RF or DMA safety. */
__attribute__((weak)) const ar9285_board_entry *ar9285_board_catalogue(unsigned *count){
    if(count)*count=0;
    return 0;
}
const ar9285_platform_profile *ar9285_board_select(const ar9285_board_entry *entries,
    unsigned count,uint32_t subsystem,const ar9285_info *b){
    if(!entries||!count||count>256||!b||!subsystem||subsystem==UINT32_MAX||
       b->revision!=2||(b->rf_silent&1u))return 0;
    const ar9285_platform_profile *match=0;
    for(unsigned i=0;i<count;i++){
        const ar9285_board_entry *e=&entries[i];
        const ar9285_platform_profile *p=&e->profile;
        if(e->subsystem!=subsystem||e->revision!=b->revision||
           e->eeprom_version!=b->version||
           p->policy.regdomain[0]!=b->regdomain[0]||
           p->policy.regdomain[1]!=b->regdomain[1])continue;
        unsigned same=1;
        for(unsigned k=0;k<6;k++)if(p->mac[k]!=b->mac[k])same=0;
        if(!same)continue;
        if(match||!p->attest||!p->board_setup||!p->verify)return 0;
        match=p;
    }
    return match;
}
__attribute__((weak)) const ar9285_platform_profile *ar9285_platform_profile_get(void){
    unsigned count=0;uint32_t subsystem;
    const ar9285_info *b=ar9285_get_info();
    if(!b||!ar9285_get_subsystem(&subsystem))return 0;
    const ar9285_board_entry *entries=ar9285_board_catalogue(&count);
    return ar9285_board_select(entries,count,subsystem,b);
}

static ar9285_power_policy effective;
int ar9285_platform_boot_config(ar9285_init_config *c,ar9285_transport *t,uint64_t bar)
{
    const ar9285_platform_profile *p=ar9285_platform_profile_get();
    const ar9285_info *b=ar9285_get_info();
    if(!c||!t||!t->engine||t->active||t->engine->state!=AR9285_DMA_OFF||
       !p||!b||b->revision!=2||(b->rf_silent&1u)||!p->attest||
       !p->board_setup||!p->verify||!bar||(bar&4095)||
       bar>UINT64_MAX-0x10000||p->indoor>1||p->high_power>1||
       p->channel<1||p->channel>13||p->queue>=10||
       p->tries<1||p->tries>15||p->rate>31||p->power>63||
       p->duration>32767||p->requested<0||p->requested>63||
       p->ctl_group>240||(p->ctl_group&15)||
       p->country[0]<'A'||p->country[0]>'Z'||
       p->country[1]<'A'||p->country[1]>'Z')return 0;
    for(unsigned i=0;i<6;i++)if(p->mac[i]!=b->mac[i])return 0;
    if(p->policy.regdomain[0]!=b->regdomain[0]||
       p->policy.regdomain[1]!=b->regdomain[1])return 0;
    effective=p->policy;
    if(!ar9285_reg_apply_verified(&effective,p->country,(int)p->indoor))return 0;
    effective.local_channels&=p->policy.local_channels;
    effective.passive_channels|=p->policy.passive_channels;
    for(unsigned i=0;i<13;i++)
        if(p->policy.local_eirp[i]<effective.local_eirp[i])
            effective.local_eirp[i]=p->policy.local_eirp[i];
    int limit;
    if(!ar9285_power_limit(b,&effective,p->channel,p->requested,&limit)||
       !p->attest(p->ctx,b,bar,t))return 0;
    t->channel=p->channel;t->queue=p->queue;t->rate=p->rate;
    t->tries=p->tries;t->power=p->power;t->duration=p->duration;
    *c=(ar9285_init_config){0};
    c->transport=t;c->policy=&effective;c->requested=limit;
    c->high_power=p->high_power;c->ctl_group=p->ctl_group;
    c->country[0]=p->country[0];c->country[1]=p->country[1];
    c->indoor=p->indoor;c->board_setup=p->board_setup;
    c->verify=p->verify;c->platform=p->ctx;
    return 1;
}
