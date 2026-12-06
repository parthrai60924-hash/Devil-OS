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

static int poll_clear(const ar9285_reset_io *io,unsigned r,uint32_t mask){
    for(unsigned i=0;i<100;i++){
        uint32_t v=io->read(io->ctx,r);
        if(v==UINT32_MAX)return 0;
        if(!(v&mask))return 1;
        if(!io->delay(io->ctx,100))return 0;
    }
    return 0;
}
static int cal_idle(const ar9285_reset_io *io){
    if(!io||!io->read||!io->write||!io->delay)return 0;
    uint32_t rtc=io->read(io->ctx,0x7044),cr=io->read(io->ctx,8),agc=io->read(io->ctx,AGC);
    return rtc!=UINT32_MAX&&(rtc&15)==2&&cr!=UINT32_MAX&&!(cr&4)&&
        agc!=UINT32_MAX&&!(agc&(CAL|NF))&&io->read(io->ctx,0x0840)==0;
}
int ar9285_iq_calibrate(const ar9285_reset_io *io){
    if(!cal_idle(io))return 0;
    uint32_t timing=io->read(io->ctx,0x9920),mode=io->read(io->ctx,0x99f0);
    if(timing==UINT32_MAX||mode==UINT32_MAX||(timing&0x10000))return 0;
    io->write(io->ctx,0x99f0,0);
    io->write(io->ctx,0x9920,(timing&~0x1f000u)|0x1a000u);
    if(!poll_clear(io,0x9920,0x10000))goto fail;
    uint32_t i=io->read(io->ctx,0x9c10),q=io->read(io->ctx,0x9c14),c=io->read(io->ctx,0x9c18);
    if(i==UINT32_MAX||q==UINT32_MAX||c==UINT32_MAX)goto fail;
    uint64_t denom=((uint64_t)i/2+q/2)/128,qd=q/64;
    if(!denom||!qd)goto fail;
    int64_t corr=(int32_t)c;
    int64_t ic=-corr/(int64_t)denom,qc=(int64_t)(i/qd)-64;
    if(ic<-32||ic>31)goto fail;
    if(qc>15)qc=15;
    if(qc<-16)qc=-16;
    io->write(io->ctx,0x9920,(timing&~0xfffu)|(((uint32_t)ic&63)<<5)|((uint32_t)qc&31)|0x800);
    io->write(io->ctx,0x99f0,mode);
    return 1;
fail:
    io->write(io->ctx,0x9920,timing);io->write(io->ctx,0x99f0,mode);return 0;
}
int ar9285_noise_measure(const ar9285_reset_io *io,int *dbm){
    if(!dbm||!cal_idle(io))return 0;
    uint32_t old=io->read(io->ctx,AGC);
    io->write(io->ctx,AGC,old|0x28002);
    if(!poll_clear(io,AGC,NF)){io->write(io->ctx,AGC,old);return 0;}
    uint32_t v=io->read(io->ctx,0x9864);
    io->write(io->ctx,AGC,old);
    if(v==UINT32_MAX)return 0;
    int n=(int)((v>>19)&511);if(n&256)n-=512;
    if(n<-127||n>=0)return 0;
    *dbm=n;return 1;
}
