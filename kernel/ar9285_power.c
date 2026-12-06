#include "ar9285_power.h"
/* AR5416 4K power table offset is -5 dB (ath9k eeprom.h/eeprom_4k.c).
 * Reject an unrepresentable target instead of wrapping a six-bit field. */
int ar9285_power_words(const ar9285_info *b,const ar9285_power_policy *p,
                       const ar9285_rate_power *r,int requested,uint32_t words[4]){
    int cap;
    if(!r||!words||!ar9285_power_limit(b,p,r->channel,requested,&cap))return 0;
    uint32_t w[4]={0};
    for(unsigned i=0;i<16;i++){
        int target=r->rate_target[i];
        if(target<-128||target>126)return 0;
        if(target>cap)target=cap;
        if(target<-10)return 0;
        if(target>53)target=53;
        w[i/4]|=(uint32_t)(target+10)<<((i%4)*8);
    }
    for(unsigned i=0;i<4;i++)words[i]=w[i];
    return 1;
}
int ar9285_program_legacy_power(const ar9285_reset_io *io,const ar9285_info *b,
    const ar9285_power_policy *p,const ar9285_rate_power *r,int requested){
    static const unsigned regs[4]={0x9934,0x9938,0xa234,0xa238};
    uint32_t w[4];
    if(!io||!io->read||!io->write||!ar9285_power_words(b,p,r,requested,w))return 0;
    /* Require awake, no active queues, and no receive engine. */
    uint32_t rtc=io->read(io->ctx,0x7044),cr=io->read(io->ctx,0x0008);
    if(rtc==UINT32_MAX||(rtc&15)!=2||cr==UINT32_MAX||(cr&4)||
       io->read(io->ctx,0x0840)!=0)return 0;
    for(unsigned i=0;i<4;i++)if(io->read(io->ctx,regs[i])==UINT32_MAX)return 0;
    for(unsigned i=0;i<4;i++){
        io->write(io->ctx,regs[i],w[i]);
        if(io->read(io->ctx,regs[i])!=w[i])return 0;
    }
    return 1;
}
