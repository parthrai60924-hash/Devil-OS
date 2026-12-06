#include <assert.h>
#include "ar9285_init.h"
/* Rejection tests use real component code. No actual MMIO is accessed. */
static unsigned writes,masters;
static uint32_t rd(void *ctx,unsigned r){(void)ctx;(void)r;return UINT32_MAX;}
static void wr(void *ctx,unsigned r,uint32_t v){(void)ctx;(void)r;(void)v;writes++;}
static int delay(void *ctx,unsigned us){(void)ctx;(void)us;return 1;}
static int master(void *ctx,int enabled){(void)ctx;assert(!enabled);masters++;return 1;}
static int ee(void *ctx,unsigned reg,uint16_t *v){(void)ctx;(void)reg;(void)v;return 0;}
static int board(void *ctx,const ar9285_info *i,const ar9285_tables *t,unsigned ch){(void)ctx;(void)i;(void)t;(void)ch;assert(0);return 0;}
static int verify(void *ctx,unsigned ch,int limit){(void)ctx;(void)ch;(void)limit;assert(0);return 0;}
int main(void){
    ar9285_engine e={.io={0,rd,wr,delay},.bus_master=master};
    ar9285_transport t={.engine=&e,.channel=1};
    ar9285_power_policy p={0};ar9285_rate_power power={.channel=1};
    ar9285_init_config c={.transport=&t,.eeprom=ee,.policy=&p,.legacy=&power,.board_setup=board,.verify=verify};
    ar9285_init_result r;wifi_transport out;
    assert(!ar9285_initialize(0,&r,&out)&&r.state==AR9285_INIT_OFF);
    assert(!ar9285_initialize(&c,&r,&out)&&r.state==AR9285_INIT_ERROR&&!writes&&!out.tx&&masters==1);
    t.active=1;assert(!ar9285_initialize(&c,&r,&out)&&masters==1);
    t.active=0;power.channel=6;
    assert(!ar9285_switch_channel(&c,6,&r,&out)&&t.channel==1&&masters==1);
    p.board_channels=p.local_channels=32;
    p.passive_channels=32;
    assert(!ar9285_switch_channel(&c,6,&r,&out)&&t.channel==1&&masters==1);
    p.passive_channels=0;
    assert(!ar9285_switch_channel(&c,6,&r,&out)&&t.channel==0&&!t.active&&masters==2);
    assert(r.state==AR9285_INIT_ERROR&&!out.tx);
    return 0;
}
