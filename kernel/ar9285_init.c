#include "ar9285_init.h"
#include "ar9285_cal.h"
/* Program the validated EEPROM station address without altering mode flags.
 * AR9002 STA_ID0/STA_ID1, as documented in ath9k reg.h. */
static int program_station_mac(const ar9285_reset_io *io,const ar9285_info *b){
    uint32_t lo=(uint32_t)b->mac[0]|((uint32_t)b->mac[1]<<8)|
        ((uint32_t)b->mac[2]<<16)|((uint32_t)b->mac[3]<<24);
    uint32_t hi=(uint32_t)b->mac[4]|((uint32_t)b->mac[5]<<8);
    uint32_t old=io->read(io->ctx,0x8004);
    if(old==UINT32_MAX||io->read(io->ctx,0x0840)!=0||
       (io->read(io->ctx,8)&4u))return 0;
    hi|=old&0xffff0000u;
    io->write(io->ctx,0x8000,lo);
    io->write(io->ctx,0x8004,hi);
    return io->read(io->ctx,0x8000)==lo&&io->read(io->ctx,0x8004)==hi;
}
/* AR9285 4K EEPROM modal baseband configuration (20 MHz).
 * Layout/register reference: Linux ath9k eeprom.h, eeprom_4k.c,
 * ar9002_phy.h. Includes modal analog bias and fractional synthesizer.
 * Apply only after the platform's initial PHY register table. */
static uint32_t modal_le32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|
        ((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
/* AR9285 2.4 GHz fractional synthesizer and 4K modal analog bias.
 * Register definitions: ath9k reg.h, ar9002_phy.h. The platform must
 * establish the initial PHY table and analog bus access first. */
static int program_rf(const ar9285_reset_io *io,const uint8_t *m,unsigned ch){
    if(ch<1||ch>13)return 0;
    unsigned ob[5],d1[5],d2[5],v=m[37];
    ob[0]=m[25]&15;d1[0]=m[26]&15;d2[0]=v?m[36]&15:d1[0];
    for(unsigned i=1;i<5;i++){
        ob[i]=v?m[25]>>4:ob[0];
        d1[i]=v?m[26]>>4:d1[0];
        d2[i]=v?m[36]>>4:d2[0];
    }
    if(v>=2){
        ob[2]=m[38]&15;ob[3]=m[38]>>4;ob[4]=m[39]&15;
        d1[2]=m[40]&15;d1[3]=m[40]>>4;d1[4]=m[41]&15;
        d2[2]=m[42]&15;d2[3]=m[42]>>4;d2[4]=m[43]&15;
    }
    uint32_t a=0,b=0;
    for(unsigned i=0;i<5;i++){
        if(ob[i]>7||d1[i]>7||d2[i]>7)return 0;
        a|=(uint32_t)ob[i]<<(21-3*i);
        b|=(uint32_t)d2[i]<<(23-3*i);
    }
    for(unsigned i=0;i<3;i++)a|=(uint32_t)d1[i]<<(6-3*i);
    b|=(uint32_t)d1[3]<<29;b|=(uint32_t)d1[4]<<26;
    uint32_t r3=io->read(io->ctx,0x7828),r4=io->read(io->ctx,0x782c);
    uint32_t synth=io->read(io->ctx,0x9874),cck=io->read(io->ctx,0xa204);
    if(r3==UINT32_MAX||r4==UINT32_MAX||synth==UINT32_MAX||cck==UINT32_MAX)return 0;
    r3=(r3&~0x00ffffffu)|a;r4=(r4&~0xfffff800u)|b;
    io->write(io->ctx,0x7828,r3);
    if(!io->delay(io->ctx,100)||io->read(io->ctx,0x7828)!=r3)return 0;
    io->write(io->ctx,0x782c,r4);
    if(!io->delay(io->ctx,100)||io->read(io->ctx,0x782c)!=r4)return 0;
    /* 40 MHz reference, 30 MHz effective reference, 17 fractional bits. */
    unsigned mhz=2407+5*ch;
    synth=(synth&0xc0000000u)|0x30000000u|((mhz<<17)/30u);
    cck&=~0x10u;
    io->write(io->ctx,0xa204,cck);
    io->write(io->ctx,0x9874,synth);
    return io->delay(io->ctx,1000)&&io->read(io->ctx,0xa204)==cck&&
        io->read(io->ctx,0x9874)==synth;
}
static int program_board_baseband(const ar9285_init_config *c,const ar9285_info *b){
    const ar9285_reset_io *io=&c->transport->engine->io;
    uint8_t raw[376];uint16_t w,checksum=0;
    if(b->revision!=2||!c->eeprom(c->eeprom_ctx,0,&w)||w!=0xa55a)return 0;
    for(unsigned i=0;i<188;i++){
        if(!c->eeprom(c->eeprom_ctx,64+i,&w))return 0;
        checksum^=w;raw[2*i]=(uint8_t)w;raw[2*i+1]=(uint8_t)(w>>8);
    }
    if(checksum!=0xffff||raw[0]!=120||raw[1]!=1||
       (raw[4]|((unsigned)raw[5]<<8))!=b->version||
       raw[18]!=1||raw[19]!=1)return 0;
    for(unsigned i=0;i<6;i++)if(raw[12+i]!=b->mac[i])return 0;
    const uint8_t *m=raw+52;
    unsigned minor=b->version&0xfff;
    unsigned atten=minor>=3?m[10]:23;
    if(m[9]>127||atten>127||m[11]>127||
       (minor>=3&&(m[31]>63||m[32]>31||m[34]>63||m[35]>31)))return 0;
    uint32_t gain=(atten<<7)|((uint32_t)m[11]<<14);
    uint32_t extra=(uint32_t)m[31]|((uint32_t)m[32]<<12)|
        ((uint32_t)m[34]<<6)|((uint32_t)m[35]<<17);
    struct setting {unsigned reg;uint32_t mask,value;} settings[]={
        {0x9964,UINT32_MAX,modal_le32(m+4)},
        {0x9960,0,modal_le32(m)},
        {0x9920,0x7ffu,((uint32_t)(m[22]&63)<<5)|(m[23]&31)},
        {0x9848,0x001fff80u,gain},{0xa848,0x001fff80u,gain},
        {0xa20c,0x003fffffu,extra},{0xb20c,0x003fffffu,extra},
        {0x9844,0x3f80u,(uint32_t)m[9]<<7},
        {0x9850,0xffu,m[12]},
        {0x9828,0xff0000u,(uint32_t)m[16]<<16},
        {0x9834,UINT32_MAX,((uint32_t)m[15]*0x01010000u)|((uint32_t)m[17]*0x101u)},
        {0x9864,0xff000u,(uint32_t)m[18]<<12},
        {0x99b8,0xffu,m[18]},
        {0x9824,0xffffu,(uint32_t)m[28]|((uint32_t)m[29]<<8)}
    };
    uint32_t values[sizeof(settings)/sizeof(settings[0])];
    if(io->read(io->ctx,0x0840)!=0||
       (io->read(io->ctx,8)&4u)||(io->read(io->ctx,0x7044)&15u)!=2)return 0;
    for(unsigned i=0;i<sizeof(settings)/sizeof(settings[0]);i++){
        if(minor<3&&(i==5||i==6))continue;
        uint32_t old=io->read(io->ctx,settings[i].reg);
        if(old==UINT32_MAX)return 0;
        values[i]=(old&~settings[i].mask)|settings[i].value;
    }
    for(unsigned i=0;i<sizeof(settings)/sizeof(settings[0]);i++){
        if(minor<3&&(i==5||i==6))continue;
        io->write(io->ctx,settings[i].reg,values[i]);
        if(io->read(io->ctx,settings[i].reg)!=values[i])return 0;
    }
    return program_rf(io,m,c->transport->channel);
}
/* Intersect authenticated local rules with existing platform restrictions. */
static int verified_policy(const ar9285_init_config *c,ar9285_power_policy *p){
    if(!c||!c->policy||c->indoor>1)return 0;
    *p=*c->policy;
    if(!ar9285_reg_apply_verified(p,c->country,(int)c->indoor))return 0;
    p->local_channels &= c->policy->local_channels;
    p->passive_channels |= c->policy->passive_channels;
    for(unsigned i=0;i<13;i++)if(c->policy->local_eirp[i]<p->local_eirp[i])
        p->local_eirp[i]=c->policy->local_eirp[i];
    return p->local_channels!=0;
}
/* Serialized, explicit initialization entry point. Never start DMA before
 * authenticated policy, board setup, calibration and RF verification. */
int ar9285_initialize(const ar9285_init_config *c,ar9285_init_result *s,wifi_transport *out){
    if(!s||!out)return 0;
    s->state=AR9285_INIT_OFF;s->failed_stage=0;s->noise_dbm=0;s->pa_offset=0;
    *out=(wifi_transport){0};
    if(!c||!c->transport||!c->transport->engine||!c->eeprom||!c->policy||
       !c->legacy||!c->board_setup||!c->verify||c->high_power>1)return 0;
    ar9285_transport *t=c->transport;ar9285_engine *e=t->engine;
    const ar9285_reset_io *io=&e->io;
    if(t->active||e->state!=AR9285_DMA_OFF||!io->read||!io->write||!io->delay||!e->bus_master||
       c->legacy->channel!=t->channel||(c->ht&&(c->ht->primary!=t->channel||c->ht->secondary)))return 0;
    ar9285_info b;ar9285_tables tables;ar9285_pdadc pd;
    unsigned rev;int limit;
    ar9285_power_policy authenticated;
    if(!verified_policy(c,&authenticated))goto error;
    if(!ar9285_revision(io->read(io->ctx,0x4020),&rev)||rev!=2||
       !ar9285_eeprom_read_info(c->eeprom,c->eeprom_ctx,&b))goto error;
    b.revision=rev;
    if(b.rf_silent&1u)goto error; /* no GPIO RF-kill implementation */
    if(!ar9285_read_tables(c->eeprom,c->eeprom_ctx,&tables)||
       !ar9285_power_limit(&b,&authenticated,t->channel,c->requested,&limit)||
       !ar9285_generate_pdadc(&tables,t->channel,&pd))goto error;
    s->state=AR9285_INIT_VALIDATED;
    if(io->read(io->ctx,0x0840)!=0||
       (io->read(io->ctx,8)&4u)||!e->bus_master(io->ctx,0))goto error;
    if(!ar9285_reset_sequence(io,AR9285_RESET_WARM))goto error;
    s->state=AR9285_INIT_RESET;
    if(!c->board_setup(c->platform,&b,&tables,t->channel)||
       !program_board_baseband(c,&b)||!program_station_mac(io,&b))goto error;
    s->state=AR9285_INIT_BOARD;
    if(!ar9285_cl_calibrate(io,rev,c->ht!=0)||
       !ar9285_pa_calibrate(io,rev,c->high_power,&s->pa_offset)||
       !ar9285_iq_calibrate(io)||!ar9285_noise_measure(io,&s->noise_dbm))goto error;
    s->state=AR9285_INIT_CALIBRATED;
    if(!ar9285_program_pdadc(io,&pd)||
       !ar9285_program_legacy_power(io,&b,&authenticated,c->legacy,limit)||
       (c->ht&&!ar9285_program_ht_power(io,&b,&authenticated,c->ht,limit,limit)))goto error;
    s->state=AR9285_INIT_POWER;
    /* RF quality and board-dependent power mapping must be verified before
     * the MAC can emit automatic acknowledgements or data frames. */
    if(!c->verify(c->platform,t->channel,limit))goto error;
    if(!ar9285_transport_start(t,out))goto error;
    s->state=AR9285_INIT_READY;
    return 1;
error:
    s->failed_stage=s->state;s->state=AR9285_INIT_ERROR;
    if(e->state!=AR9285_DMA_OFF)(void)ar9285_transport_stop(t);
    if(!e->bus_master(io->ctx,0))e->state=AR9285_DMA_FAULT;
    return 0;
}

int ar9285_switch_channel(const ar9285_init_config *c,unsigned channel,
    ar9285_init_result *s,wifi_transport *out){
    if(!c||!s||!out||!c->transport||!c->transport->engine||!c->policy||
       !c->eeprom||!c->legacy||!c->board_setup||!c->verify||
       channel<1||channel>13||c->legacy->channel!=channel||
       (c->ht&&(c->ht->primary!=channel||c->ht->secondary)))return 0;
    ar9285_transport *t=c->transport;
    ar9285_engine *e=t->engine;
    if(!e->io.read||!e->io.write||!e->io.delay||!e->bus_master||
       e->state==AR9285_DMA_FAULT||c->high_power>1)return 0;
    /* Reject forbidden channels before touching the active radio. The EEPROM
     * identity is checked again by initialize after stopping DMA. */
    ar9285_power_policy authenticated;
    if(!verified_policy(c,&authenticated))return 0;
    unsigned bit=1u<<(channel-1);
    if(!(authenticated.board_channels&authenticated.local_channels&bit)||
       (authenticated.passive_channels&bit))return 0;
    *out=(wifi_transport){0};
    s->state=AR9285_INIT_OFF;s->failed_stage=0;s->noise_dbm=0;s->pa_offset=0;
    if(!ar9285_transport_stop(t)){
        s->state=AR9285_INIT_ERROR;return 0;
    }
    t->channel=channel;
    if(!ar9285_initialize(c,s,out)){
        t->active=0;t->channel=0;
        *out=(wifi_transport){0};
        return 0;
    }
    return 1;
}
