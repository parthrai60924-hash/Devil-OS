#include "ar9285_reset.h"
/* Register reference: Linux ath9k reg.h/hw.c (AR9002 PCIe).
 * Independent implementation, restricted to a quiescent AR9285. */
enum { HOST_RESET=0x4000, RTC_MAC_RESET=0x7000, RTC_RESET=0x7040,
       RTC_STATUS=0x7044, RTC_WAKE=0x704c };
static int wait_bits(const ar9285_reset_io *io,unsigned reg,uint32_t mask,uint32_t wanted){
    for(unsigned i=0;i<100;i++){
        uint32_t v=io->read(io->ctx,reg);
        if(v==UINT32_MAX)return 0;
        if((v&mask)==wanted)return 1;
        if(!io->delay(io->ctx,100))return 0;
    }
    return 0;
}
static void wr(const ar9285_reset_io *io,unsigned reg,uint32_t value){
    io->write(io->ctx,reg,value);
    (void)io->read(io->ctx,reg);
}
int ar9285_reset_sequence(const ar9285_reset_io *io,unsigned mode){
    if(!io||!io->read||!io->write||!io->delay||mode<1||mode>3)return 0;
    uint32_t host=io->read(io->ctx,HOST_RESET),wake=io->read(io->ctx,RTC_WAKE);
    if(host!=0||wake==UINT32_MAX)return 0;
    wr(io,RTC_WAKE,3);
    if(mode==AR9285_RESET_POWER_ON){
        wr(io,HOST_RESET,1);
        wr(io,RTC_RESET,0);
        if(!io->delay(io->ctx,2))goto fail;
        wr(io,HOST_RESET,0);
        wr(io,RTC_RESET,1);
    }
    if(!wait_bits(io,RTC_STATUS,15,2))goto fail;
    wr(io,HOST_RESET,1);
    wr(io,RTC_MAC_RESET,mode==AR9285_RESET_COLD?3:1);
    if(!io->delay(io->ctx,100))goto fail;
    wr(io,RTC_MAC_RESET,0);
    if(!wait_bits(io,RTC_MAC_RESET,3,0))goto fail;
    wr(io,HOST_RESET,0);
    if(!wait_bits(io,RTC_STATUS,15,2))goto fail;
    return 1;
fail:
    /* Do not permit downstream initialization on failure. Keep host reset
     * asserted rather than allow a partially reset MAC to operate. */
    wr(io,HOST_RESET,1);
    return 0;
}
