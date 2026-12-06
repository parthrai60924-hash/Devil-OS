#include <assert.h>
#include "ar9285_regulatory.h"
int main(void){
    ar9285_info board={.regdomain={0x1234,0x56}};
    ar9285_power_policy p={.regdomain={0x1234,0x56},.board_channels=0x1fff,.local_channels=0x7ff,.antenna_gain=6};
    p.board_max[0]=36;p.local_eirp[0]=40;
    int limit=999;
    assert(ar9285_power_limit(&board,&p,1,50,&limit)&&limit==34);
    assert(ar9285_power_limit(&board,&p,1,20,&limit)&&limit==20);
    p.board_max[0]=30;assert(ar9285_power_limit(&board,&p,1,50,&limit)&&limit==30);
    assert(!ar9285_power_limit(&board,&p,12,20,&limit));
    assert(!ar9285_power_limit(&board,&p,0,20,&limit));
    p.passive_channels=1;assert(!ar9285_power_limit(&board,&p,1,20,&limit));
    p.passive_channels=0;p.regdomain[0]=0;assert(!ar9285_power_limit(&board,&p,1,20,&limit));
    p.regdomain[0]=0x1234;p.local_channels=0;assert(!ar9285_power_limit(&board,&p,1,20,&limit));
    p.local_channels=1;p.local_eirp[0]=-128;assert(!ar9285_power_limit(&board,&p,1,20,&limit));
    /* Synthetic jurisdiction, not actual legal limits. */
    static const ar9285_reg_rule rules[]={
        {2402000,2482000,20000,40,0},
        {2457000,2482000,20000,24,AR9285_REG_INDOOR}
    };
    static const ar9285_reg_country db[]={{{'X','Z'},rules,2}};
    p.board_channels=0x1fff;p.board_max[0]=36;p.board_max[12]=36;
    assert(ar9285_reg_apply(&p,db,1,"XZ",0));
    assert(ar9285_power_limit(&board,&p,1,50,&limit)&&limit==34);
    assert(!ar9285_power_limit(&board,&p,13,50,&limit));
    assert(ar9285_reg_apply(&p,db,1,"XZ",1));
    assert(ar9285_power_limit(&board,&p,13,50,&limit)&&limit==18);
    assert(!ar9285_reg_apply(&p,db,1,"YY",1)&&!p.local_channels);
    assert(!ar9285_power_limit(&board,&p,1,20,&limit));
    return 0;
}
