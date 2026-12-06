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
    if(!ar9285_revision(io->read(io->ctx,0x4020),&rev)||rev!=2||
       !ar9285_eeprom_read_info(c->eeprom,c->eeprom_ctx,&b))goto error;
    b.revision=rev;
    if(b.rf_silent&1u)goto error; /* no GPIO RF-kill implementation */
    if(!ar9285_read_tables(c->eeprom,c->eeprom_ctx,&tables)||
       !ar9285_power_limit(&b,c->policy,t->channel,c->requested,&limit)||
       !ar9285_generate_pdadc(&tables,t->channel,&pd))goto error;
    s->state=AR9285_INIT_VALIDATED;
    if(io->read(io->ctx,0x0840)!=0||
       (io->read(io->ctx,8)&4u)||!e->bus_master(io->ctx,0))goto error;
    if(!ar9285_reset_sequence(io,AR9285_RESET_WARM))goto error;
    s->state=AR9285_INIT_RESET;
    if(!c->board_setup(c->platform,&b,&tables,t->channel)||
       !program_station_mac(io,&b))goto error;
    s->state=AR9285_INIT_BOARD;
    if(!ar9285_cl_calibrate(io,rev,c->ht!=0)||
       !ar9285_pa_calibrate(io,rev,c->high_power,&s->pa_offset)||
       !ar9285_iq_calibrate(io)||!ar9285_noise_measure(io,&s->noise_dbm))goto error;
    s->state=AR9285_INIT_CALIBRATED;
    if(!ar9285_program_pdadc(io,&pd)||
       !ar9285_program_legacy_power(io,&b,c->policy,c->legacy,limit)||
       (c->ht&&!ar9285_program_ht_power(io,&b,c->policy,c->ht,limit,limit)))goto error;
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
    unsigned bit=1u<<(channel-1);
    if(!(c->policy->board_channels&c->policy->local_channels&bit)||
       (c->policy->passive_channels&bit))return 0;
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
