#include <assert.h>
#include "ar9285_tables.h"
int main(void){
    ar9285_tables t={0};
    for(unsigned i=0;i<3;i++){
        t.cck[i][0]=t.ofdm[i][0]=t.ht20[i][0]=t.ht40[i][0]=i==2?255:112+60*i;
        for(unsigned j=1;j<5;j++)t.cck[i][j]=t.ofdm[i][j]=40;
        for(unsigned j=1;j<9;j++)t.ht20[i][j]=t.ht40[i][j]=40;
    }
    ar9285_ctl_table ctl={.count=3};
    unsigned modes[]={1,2,5};
    for(unsigned i=0;i<3;i++){
        ctl.entry[i].index=0x10|modes[i];ctl.entry[i].count=2;
        ctl.entry[i].edge[0]=(ar9285_ctl_edge){112,20+i,1};
        ctl.entry[i].edge[1]=(ar9285_ctl_edge){172,30,0};
    }
    ar9285_info b={.regdomain={1,2}};
    ar9285_power_policy p={.regdomain={1,2},.board_channels=3,.local_channels=3,
        .board_max={30,30},.local_eirp={30,30}};
    ar9285_rate_power l;ar9285_ht_power h;
    assert(ar9285_calculate_rate_power(&t,&ctl,&b,&p,0x10,2,0,40,0,&l,&h));
    assert(l.rate_target[0]==21&&l.rate_target[8]==20&&h.target[0]==22);
    ctl.entry[0].edge[0].flags=0;
    assert(!ar9285_calculate_rate_power(&t,&ctl,&b,&p,0x10,2,0,40,0,&l,&h));
    assert(!ar9285_calculate_rate_power(&t,&ctl,&b,&p,0x20,1,0,40,0,&l,&h));
    return 0;
}
