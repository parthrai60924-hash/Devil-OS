#include <assert.h>
#include "ar9285_dma.h"
int main(void){
    ar9285_desc d;unsigned n=0,mhz=0;uint32_t w=0;
    assert(ar9285_channel_word(1,0x80000000,&w,&mhz)&&mhz==2412&&w==(0xb0000000u|(2412u*131072u/30)));
    assert(ar9285_channel_word(13,0,&w,&mhz)&&mhz==2472);
    assert(!ar9285_channel_word(14,0,&w,&mhz));
    assert(ar9285_rx_prepare(&d,0x1000,0x2000,2048)&&d.word[1]==0x1000&&d.word[3]==2048);
    assert(!ar9285_rx_prepare(&d,0xfffffffcu,0,2048));
    assert(ar9285_rx_result(&d,2048,&n)==0);
    d.word[5]=64;d.word[12]=3;assert(ar9285_rx_result(&d,2048,&n)==1&&n==60);
    d.word[12]=7;assert(ar9285_rx_result(&d,2048,&n)==-1);
    d.word[12]=3;d.word[5]=0x1040;assert(ar9285_rx_result(&d,2048,&n)==-1);
    assert(ar9285_tx_prepare(&d,0x3000,64,0xb,3,10,100));
    assert(d.word[2]==(68u|(10u<<16))&&d.word[3]==64&&d.word[5]==0xb);
    assert(ar9285_tx_result(&d)==0);d.word[23]=1;d.word[15]=1;assert(ar9285_tx_result(&d)==1);
    d.word[15]=2;assert(ar9285_tx_result(&d)==-1);
    assert(!ar9285_tx_prepare(&d,0x3000,64,0xb,0,10,100));
    return 0;
}
