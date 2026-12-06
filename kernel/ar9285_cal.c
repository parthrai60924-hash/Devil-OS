#include "ar9285_cal.h"
/* Register reference: Linux ath9k reg.h and ar9002_calib.c.
 * This stage deliberately excludes PA, carrier-leak and periodic IQ/NF
 * calibration; those require chip revision-specific board initialization. */
enum { AGC=0x9860, ADC=0x982c, CAL=1, NF=2, FILTER=0x10000, ADC_OFF=0x8000 };
int ar9285_agc_calibrate(const ar9285_reset_io *io){
    if(!io||!io->read||!io->write||!io->delay)return 0;
    uint32_t a=io->read(io->ctx,AGC),d=io->read(io->ctx,ADC);
    if(a==UINT32_MAX||d==UINT32_MAX||(a&(CAL|NF)))return 0;
    io->write(io->ctx,ADC,d&~ADC_OFF);
    io->write(io->ctx,AGC,a|FILTER|CAL);
    int ok=0;
    for(unsigned i=0;i<100;i++){
        uint32_t v=io->read(io->ctx,AGC);
        if(v==UINT32_MAX)break;
        if(!(v&CAL)){ok=1;break;}
        if(!io->delay(io->ctx,100))break;
    }
    uint32_t v=io->read(io->ctx,AGC);
    if(v!=UINT32_MAX)io->write(io->ctx,AGC,(v&~(FILTER|CAL))|(a&FILTER));
    else ok=0;
    io->write(io->ctx,ADC,d);
    return ok;
}
