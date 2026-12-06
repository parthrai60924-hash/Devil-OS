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
