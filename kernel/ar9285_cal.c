#include "ar9285_cal.h"
/* Register reference: Linux ath9k reg.h and ar9002_calib.c.
 * Calibration routines require chip revision-specific board initialization. */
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

/* AR9285 1.2 analog PA comparator successive approximation.
 * Preserve all touched analog state other than the seven-bit offset.
 * No TX queue or RF transmission is enabled by this operation. */
int ar9285_pa_calibrate(const ar9285_reset_io *io,unsigned rev,unsigned hp,unsigned *offset){
    static const unsigned regs[]={0x786c,0x7854,0x7820,0x7824,0x7868,
        0x783c,0x7838,0x7834,0x7828,0x9808};
    uint32_t saved[10];
    if(!offset||rev!=2||hp>1||!cal_idle(io))return 0;
    if(hp)return 2;
    for(unsigned i=0;i<10;i++){
        saved[i]=io->read(io->ctx,regs[i]);
        if(saved[i]==UINT32_MAX)return 0;
    }
    io->write(io->ctx,0x7834,saved[7]&~1u);
    io->write(io->ctx,0x9808,saved[9]|0x08000000u);
    io->write(io->ctx,0x786c,saved[0]|0x00800000u);
    io->write(io->ctx,0x7854,saved[1]|0x1a0u);
    io->write(io->ctx,0x7820,saved[2]&~0x03800800u);
    io->write(io->ctx,0x7824,saved[3]&~0x1000u);
    io->write(io->ctx,0x783c,(saved[5]&~0x1c000u)|0x1c000u);
    io->write(io->ctx,0x7838,saved[6]&~0xe0000002u);
    uint32_t trial=(saved[7]&~0x03f07801u)|0x7800u;
    io->write(io->ctx,0x7834,trial);
    io->write(io->ctx,0x7868,0xca0358a0u);
    int ok=0;unsigned result=0;
    if(!io->delay(io->ctx,30))goto restore;
    io->write(io->ctx,0x7828,saved[8]&~0x02000000u);
    for(unsigned bit=25;bit>=20;bit--){
        uint32_t mask=1u<<bit;
        io->write(io->ctx,0x7834,trial|mask);
        if(!io->delay(io->ctx,1))goto restore;
        uint32_t cmp=io->read(io->ctx,0x7840);
        if(cmp==UINT32_MAX)goto restore;
        if(cmp&1)trial|=mask;
        io->write(io->ctx,0x7834,trial);
    }
    io->write(io->ctx,0x7828,saved[8]|0x02000000u);
    if(!io->delay(io->ctx,1))goto restore;
    uint32_t cmp=io->read(io->ctx,0x7840);
    if(cmp==UINT32_MAX)goto restore;
    result=((trial>>20)&63u)*2u+(cmp&1u);
    ok=1;
restore:
    for(unsigned i=0;i<10;i++){
        uint32_t v=saved[i];
        if(ok&&i==7)v=(v&~0x03f00000u)|((result>>1)<<20);
        if(ok&&i==8)v=(v&~0x02000000u)|((result&1)<<25);
        io->write(io->ctx,regs[i],v);
    }
    if(ok)*offset=result;
    return ok;
}

/* Initial carrier-leakage/offset calibration. Register definitions verified
 * against AR9002 PHY definitions. Preserve control state across both stages. */
int ar9285_cl_calibrate(const ar9285_reset_io *io,unsigned rev,unsigned ht20){
    enum { CL=0xa358, TURBO=0x9804, TP=0xa258 };
    static const unsigned regs[]={CL,TURBO,TP,AGC,ADC};
    uint32_t saved[5];
    if(rev!=2||ht20>1||!cal_idle(io))return 0;
    for(unsigned i=0;i<5;i++){
        saved[i]=io->read(io->ctx,regs[i]);
        if(saved[i]==UINT32_MAX)return 0;
    }
    if(saved[0]&3)return 0;
    int ok=0;
    io->write(io->ctx,CL,saved[0]|2u);
    if(ht20){
        io->write(io->ctx,CL,saved[0]|3u);
        io->write(io->ctx,TURBO,saved[1]|4u);
        io->write(io->ctx,TP,saved[2]&~0x00400000u);
        io->write(io->ctx,AGC,(saved[3]&~FILTER)|CAL);
        if(!poll_clear(io,AGC,CAL))goto restore;
        io->write(io->ctx,TURBO,saved[1]);
        io->write(io->ctx,CL,saved[0]);
    }
    io->write(io->ctx,ADC,saved[4]&~ADC_OFF);
    io->write(io->ctx,TP,saved[2]|0x00400000u);
    io->write(io->ctx,AGC,saved[3]|FILTER|CAL);
    if(!poll_clear(io,AGC,CAL))goto restore;
    ok=1;
restore:
    /* Restore AGC first, then the temporary analog/PHY mode controls. */
    io->write(io->ctx,AGC,saved[3]);
    io->write(io->ctx,ADC,saved[4]);
    io->write(io->ctx,TP,saved[2]);
    io->write(io->ctx,TURBO,saved[1]);
    io->write(io->ctx,CL,saved[0]);
    for(unsigned i=0;i<5;i++)if(io->read(io->ctx,regs[i])!=saved[i])ok=0;
    return ok;
}
