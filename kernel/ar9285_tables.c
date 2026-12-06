#include "ar9285_tables.h"
/* AR5416 4K packed EEPROM layout reference: ath9k eeprom.h/eeprom_4k.c.
 * Only little-endian single-chain 376-byte layout, revision >= 2. */
static void copy(uint8_t *d,const uint8_t *s,unsigned n){while(n--)*d++=*s++;}
static int bins(const uint8_t *p,unsigned stride,unsigned rates){
    unsigned last=0,count=0;
    for(unsigned i=0;i<3;i++,p+=stride){
        if(p[0]==255){for(unsigned j=i;j<3;j++)if(p[(j-i)*stride]!=255)return 0;break;}
        if(p[0]<112||p[0]>184||(count&&p[0]<=last))return 0;
        for(unsigned j=1;j<=rates;j++)if(p[j]>63)return 0;
        last=p[0];count++;
    }
    return count!=0;
}
int ar9285_read_tables(ar9285_read_word read,void *ctx,ar9285_tables *out){
    if(!read||!out)return 0;
    uint16_t magic,w,checksum=0;uint8_t raw[376];
    if(!read(ctx,0,&magic)||magic!=0xa55a)return 0;
    for(unsigned i=0;i<188;i++){
        if(!read(ctx,64+i,&w))return 0;
        if(!i&&w!=376)return 0;
        checksum^=w;raw[2*i]=w;raw[2*i+1]=w>>8;
    }
    unsigned version=raw[4]|((unsigned)raw[5]<<8);
    if(checksum!=0xffff||(version>>12)!=0xe||(version&0xfff)<2||
       !(raw[6]&2)||(raw[7]&1)||raw[18]!=1||raw[19]!=1)return 0;
    unsigned mask=raw[72],count=0;
    if(mask&0xf0||raw[76]>15||raw[82]>15)return 0;
    for(unsigned i=0;i<4;i++)count+=(mask>>i)&1;
    if(!count||count>2||!bins(raw+120,1,0)||!bins(raw+183,5,4)||
       !bins(raw+198,5,4)||!bins(raw+213,9,8)||!bins(raw+240,9,8))return 0;
    ar9285_tables t;
    /* Volatile byte stores prevent freestanding compiler lowering to memset. */
    for(unsigned i=0;i<sizeof(t);i++)((volatile uint8_t *)&t)[i]=0;
    t.gain_mask=mask;t.overlap=raw[76];t.ht40_delta=raw[82];
    copy(t.channel_bin,raw+120,3);
    for(unsigned p=0;p<3;p++){
        copy(&t.power[p][0][0],raw+123+p*20,10);
        copy(&t.vpd[p][0][0],raw+133+p*20,10);
        if(t.channel_bin[p]==255)continue;
        for(unsigned g=0;g<count;g++)for(unsigned k=1;k<5;k++)
            if(t.power[p][g][k]<=t.power[p][g][k-1]||t.vpd[p][g][k]<t.vpd[p][g][k-1])return 0;
    }
    copy(&t.cck[0][0],raw+183,15);copy(&t.ofdm[0][0],raw+198,15);
    copy(&t.ht20[0][0],raw+213,27);copy(&t.ht40[0][0],raw+240,27);
    copy(t.ctl_index,raw+267,12);copy(&t.ctl_edges[0][0],raw+279,96);
    /* Avoid compiler-generated libc memcpy for the aggregate assignment. */
    for(unsigned i=0;i<sizeof(t);i++)((volatile uint8_t *)out)[i]=((const uint8_t *)&t)[i];
    return 1;
}
static int idle(const ar9285_reset_io *io){
    if(!io||!io->read||!io->write)return 0;
    uint32_t r=io->read(io->ctx,0x7044),c=io->read(io->ctx,8);
    return r!=UINT32_MAX&&(r&15)==2&&c!=UINT32_MAX&&!(c&4)&&io->read(io->ctx,0x0840)==0;
}
static int write_checked(const ar9285_reset_io *io,unsigned reg,uint32_t value){
    io->write(io->ctx,reg,value);return io->read(io->ctx,reg)==value;
}
int ar9285_program_pdadc(const ar9285_reset_io *io,const ar9285_pdadc *p){
    if(!p||p->count<1||p->count>2||p->overlap>15||p->gains[0]>3||
       p->gains[1]>3||(p->count==2&&p->gains[0]<=p->gains[1])||!idle(io))return 0;
    uint32_t bounds=p->overlap;
    for(unsigned i=0;i<4;i++){
        if(p->boundary[i]>63||(i&&p->boundary[i]<p->boundary[i-1]))return 0;
        bounds|=(uint32_t)p->boundary[i]<<(4+6*i);
    }
    uint32_t gain=io->read(io->ctx,0xa258);
    if(gain==UINT32_MAX||io->read(io->ctx,0xa26c)==UINT32_MAX)return 0;
    for(unsigned i=0;i<32;i++)if(io->read(io->ctx,0xa280+4*i)==UINT32_MAX)return 0;
    gain=(gain&~0x003fc000u)|((uint32_t)(p->count-1)<<14)|
         ((uint32_t)p->gains[0]<<16)|((uint32_t)(p->count==2?p->gains[1]:0)<<18);
    if(!write_checked(io,0xa258,gain)||!write_checked(io,0xa26c,bounds))return 0;
    for(unsigned i=0;i<32;i++){
        uint32_t w=0;for(unsigned j=0;j<4;j++)w|=(uint32_t)p->pdadc[4*i+j]<<(8*j);
        if(!write_checked(io,0xa280+4*i,w))return 0;
    }
    return 1;
}
int ar9285_program_ht_power(const ar9285_reset_io *io,const ar9285_info *b,
    const ar9285_power_policy *p,const ar9285_ht_power *h,int requested,int width_ceiling){
    static const unsigned regs[5]={0xa38c,0xa390,0xa3cc,0xa3d0,0xa3d4};
    int cap,other;uint32_t w[5]={0};
    if(!h||h->delta>15||width_ceiling<-128||width_ceiling>126||
       !ar9285_power_limit(b,p,h->primary,requested,&cap)||!idle(io))return 0;
    unsigned count=8;
    if(h->secondary){
        if(h->secondary>13||(h->secondary+4!=h->primary&&h->primary+4!=h->secondary)||
           !ar9285_power_limit(b,p,h->secondary,requested,&other))return 0;
        if(other<cap)cap=other;
        if(width_ceiling<cap)cap=width_ceiling;
        count=20;
    }
    for(unsigned i=0;i<count;i++){
        int t=h->target[i];if(t<-128||t>126)return 0;
        if(t>cap)t=cap;
        unsigned delta=(i>=8&&i<16)?h->delta:0;
        if(t<-10)return 0;
        if(t>53-(int)delta)t=53-(int)delta;
        w[i/4]|=(uint32_t)(t+10+(int)delta)<<(8*(i%4));
    }
    for(unsigned i=0;i<count/4;i++)if(io->read(io->ctx,regs[i])==UINT32_MAX)return 0;
    for(unsigned i=0;i<count/4;i++)if(!write_checked(io,regs[i],w[i]))return 0;
    return 1;
}

/* EEPROM power intercepts use quarter-dBm, gain boundaries half-dBm.
 * Interpolate each frequency pier independently on the common power grid,
 * then interpolate detector voltage between the two frequency piers. */
static int pd_curve(const uint8_t *p,const uint8_t *v,int x){
    unsigned k=0;
    while(k<3&&x>p[k+1])k++;
    return ((int)v[k]*(p[k+1]-x)+(int)v[k+1]*(x-p[k]))/(p[k+1]-p[k]);
}
static int pd_sat(int x){return x<0?0:x>255?255:x;}
int ar9285_generate_pdadc(const ar9285_tables *t,unsigned channel,ar9285_pdadc *out){
    if(!t||!out||channel<1||channel>13||!t->gain_mask||(t->gain_mask&0xf0)||t->overlap>15)return 0;
    unsigned count=0,gains[2]={0,0},np=0;
    for(int g=3;g>=0;g--)if(t->gain_mask&(1u<<g)){
        if(count==2)return 0;
        gains[count++]=(unsigned)g;
    }
    for(unsigned p=0;p<3;p++){
        if(t->channel_bin[p]==255)continue;
        if(p!=np||t->channel_bin[p]<112||t->channel_bin[p]>184||
           (p&&t->channel_bin[p]<=t->channel_bin[p-1]))return 0;
        np++;
        for(unsigned g=0;g<count;g++)for(unsigned k=1;k<5;k++)
            if(t->power[p][g][k]<=t->power[p][g][k-1]||t->vpd[p][g][k]<t->vpd[p][g][k-1])return 0;
    }
    if(!np)return 0;
    unsigned bin=107+5*channel,l=0,r=0;
    while(r+1<np&&t->channel_bin[r]<bin)r++;
    l=r;
    if(t->channel_bin[r]>bin&&r)l=r-1;
    unsigned lo[2],hi[2],len[2],bound[4];uint8_t curve[2][128],values[128];
    for(unsigned g=0;g<count;g++){
        unsigned a=t->power[l][g][0],b=t->power[r][g][0];
        lo[g]=a>b?a:b;
        a=t->power[l][g][4];b=t->power[r][g][4];hi[g]=a<b?a:b;
        if(hi[g]<lo[g]+2)return 0;
        len[g]=(hi[g]-lo[g])/2+1;
        for(unsigned k=0;k<len[g];k++){
            int x=(int)(lo[g]+2*k);
            int vl=pd_curve(t->power[l][g],t->vpd[l][g],x);
            int vr=pd_curve(t->power[r][g],t->vpd[r][g],x);
            if(l!=r)vl=(vl*(int)(t->channel_bin[r]-bin)+vr*(int)(bin-t->channel_bin[l]))/
                (t->channel_bin[r]-t->channel_bin[l]);
            curve[g][k]=(uint8_t)pd_sat(vl);
        }
    }
    for(unsigned g=0;g<count;g++){
        unsigned b=g+1==count?hi[g]/2:(hi[g]+lo[g+1])/4;
        bound[g]=b>63?63:b;
        if(g&&bound[g]<bound[g-1])return 0;
    }
    /* 4K EEPROM unused boundaries use the chip's default 58. */
    if(bound[count-1]>58)return 0;
    for(unsigned g=count;g<4;g++)bound[g]=58;
    unsigned n=0;
    for(unsigned g=0;g<count;g++){
        int start=g?(int)bound[g-1]-(int)(lo[g]/2)-(int)t->overlap+1:-(int)(lo[g]/2);
        int end=(int)bound[g]+(int)t->overlap-(int)(lo[g]/2);
        if(end<start)return 0;
        int lowstep=curve[g][1]-curve[g][0],highstep=curve[g][len[g]-1]-curve[g][len[g]-2];
        if(lowstep<1)lowstep=1;
        if(highstep<1)highstep=1;
        for(int k=start;k<=end&&n<127;k++){
            int v=k<0?curve[g][0]+k*lowstep:
                k>=(int)len[g]?curve[g][len[g]-1]+(k-(int)len[g]+1)*highstep:curve[g][k];
            values[n++]=(uint8_t)pd_sat(v);
        }
    }
    if(!n)return 0;
    for(unsigned k=n;k<128;k++)values[k]=values[n-1];
    out->count=(uint8_t)count;out->overlap=t->overlap;
    for(unsigned g=0;g<2;g++)out->gains[g]=(uint8_t)gains[g];
    for(unsigned g=0;g<4;g++)out->boundary[g]=(uint8_t)bound[g];
    for(unsigned k=0;k<128;k++)((volatile uint8_t *)out->pdadc)[k]=values[k];
    return 1;
}

/* Conservative CTL lookup: exact edge or flagged bounded interval only.
 * Unlike unrestricted fallback, absent coverage fails closed. */
static int ctl_cap(const ar9285_ctl_table *t,unsigned group,unsigned mode,
                   unsigned bin,int *cap){
    int found=0,limit=63;
    if(!t||!t->count||t->count>AR9285_CTL_COUNT)return 0;
    for(unsigned i=0;i<t->count;i++){
        const ar9285_ctl_entry *e=&t->entry[i];
        if(!e->index||e->index==255||!e->count||e->count>AR9285_CTL_EDGES)return 0;
        for(unsigned j=0;j<e->count;j++){
            const ar9285_ctl_edge *x=&e->edge[j];
            if(x->fbin<112||x->fbin>184||x->power_half_dbm>63||x->flags>3||
               (j&&x->fbin<=e->edge[j-1].fbin))return 0;
        }
        if((e->index&15)!=mode||(group!=0xe0&&(e->index&0xf0)!=group))continue;
        int v=-1;
        for(unsigned j=0;j<e->count;j++){
            const ar9285_ctl_edge *x=&e->edge[j];
            if(bin==x->fbin){v=x->power_half_dbm;break;}
            if(j&&bin>x[-1].fbin&&bin<x->fbin&&x[-1].flags){
                v=x[-1].power_half_dbm;break;
            }
        }
        if(v<0)return 0;
        if(v<limit)limit=v;
        found=1;
    }
    if(!found)return 0;
    if(limit<*cap)*cap=limit;
    return 1;
}
static int rate_targets(const uint8_t *p,unsigned stride,unsigned n,unsigned bin,
                        int cap,int16_t *out){
    if(!bins(p,stride,n)||cap<0)return 0;
    unsigned count=0;
    while(count<3&&p[count*stride]!=255)count++;
    unsigned r=0;
    while(r+1<count&&p[r*stride]<bin)r++;
    unsigned l=r;
    if(r&&p[r*stride]>bin)l=r-1;
    for(unsigned i=0;i<n;i++){
        unsigned a=p[l*stride+1+i],b=p[r*stride+1+i];
        int v=(int)a;
        if(l!=r)v=(int)((a*(p[r*stride]-bin)+b*(bin-p[l*stride]))/
                         (p[r*stride]-p[l*stride]));
        out[i]=(int16_t)(v<cap?v:cap);
    }
    return 1;
}
int ar9285_calculate_rate_power(const ar9285_tables *t,const ar9285_ctl_table *ctl,
    const ar9285_info *b,const ar9285_power_policy *p,unsigned group,
    unsigned primary,unsigned secondary,int requested,int width_ceiling,
    ar9285_rate_power *legacy,ar9285_ht_power *ht){
    int cap;
    if(!t||!legacy||!ht||!group||group>0xe0||(group&15)||
       !ar9285_power_limit(b,p,primary,requested,&cap)||t->ht40_delta>15)return 0;
    unsigned bin=107+5*primary;
    int cckcap=cap,ofdmcap=cap,htcap=cap;
    int16_t cck[4],ofdm[4],h20[8],h40[8],extc[4],exto[4];
    if(!ctl_cap(ctl,group,1,bin,&cckcap)||!ctl_cap(ctl,group,2,bin,&ofdmcap)||
       !ctl_cap(ctl,group,5,bin,&htcap)||
       !rate_targets(&t->cck[0][0],5,4,bin,cckcap,cck)||
       !rate_targets(&t->ofdm[0][0],5,4,bin,ofdmcap,ofdm)||
       !rate_targets(&t->ht20[0][0],9,8,bin,htcap,h20))return 0;
    if(secondary){
        int other;
        if(secondary>13||(secondary+4!=primary&&primary+4!=secondary)||
           width_ceiling<0||width_ceiling>126||
           !ar9285_power_limit(b,p,secondary,requested,&other))return 0;
        if(other<cap)cap=other;
        if(width_ceiling<cap)cap=width_ceiling;
        unsigned ext=107+5*secondary,center=(bin+ext)/2;
        int hc=cap,ec=cap,eo=cap;
        if(!ctl_cap(ctl,group,7,center,&hc)||!ctl_cap(ctl,group,1,ext,&ec)||
           !ctl_cap(ctl,group,2,ext,&eo)||
           !rate_targets(&t->ht40[0][0],9,8,center,hc,h40)||
           !rate_targets(&t->cck[0][0],5,4,ext,ec,extc)||
           !rate_targets(&t->ofdm[0][0],5,4,ext,eo,exto))return 0;
        /* Reserve the subsequent hardware HT40 calibration increment. */
        for(unsigned i=0;i<8;i++){
            if(h40[i]<(int)t->ht40_delta)return 0;
            h40[i]-=(int16_t)t->ht40_delta;
        }
    }
    legacy->channel=primary;
    static const unsigned om[8]={0,0,0,0,0,1,2,3};
    for(unsigned i=0;i<8;i++)legacy->rate_target[i]=ofdm[om[i]];
    legacy->rate_target[8]=cck[0];legacy->rate_target[9]=ofdm[0];
    legacy->rate_target[10]=cck[1];legacy->rate_target[11]=cck[1];
    legacy->rate_target[12]=cck[2];legacy->rate_target[13]=cck[2];
    legacy->rate_target[14]=cck[3];legacy->rate_target[15]=cck[3];
    ht->primary=primary;ht->secondary=secondary;ht->delta=t->ht40_delta;
    for(unsigned i=0;i<20;i++)ht->target[i]=0;
    for(unsigned i=0;i<8;i++)ht->target[i]=h20[i];
    if(secondary){
        for(unsigned i=0;i<8;i++)ht->target[8+i]=h40[i];
        int dup=h40[0]+(int)t->ht40_delta;
        ht->target[16]=(int16_t)(dup<extc[0]?dup:extc[0]);
        ht->target[17]=(int16_t)(dup<exto[0]?dup:exto[0]);
        ht->target[18]=extc[0];ht->target[19]=exto[0];
    }
    return 1;
}
