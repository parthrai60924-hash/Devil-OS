#include <assert.h>
#include <string.h>
#include "wifi_amsdu.h"
int main(void){
    uint8_t a[63]={2,1,2,3,4,5,2,2,3,4,5,6,8,0},b[64]={2,3,4,5,6,7,2,2,3,4,5,6,8,6};
    wifi_amsdu_frame v[2]={{a,sizeof a},{b,sizeof b}};
    uint8_t buf[256],out[128];unsigned count=0;
    size_t n=wifi_amsdu_pack(v,2,buf,sizeof buf);
    assert(n==144&&wifi_amsdu_validate(buf,n,&count)&&count==2);
    assert(wifi_amsdu_unpack(buf,n,0,out,sizeof out)==sizeof a&&!memcmp(a,out,sizeof a));
    assert(wifi_amsdu_unpack(buf,n,1,out,sizeof out)==sizeof b&&!memcmp(b,out,sizeof b));
    assert(!wifi_amsdu_validate(buf,n-1,&count));
    assert(!wifi_amsdu_unpack(buf,n,2,out,sizeof out));
    assert(!wifi_amsdu_pack(v,2,buf,100));
    b[12]=0x88;b[13]=0x8e;assert(!wifi_amsdu_pack(v,2,buf,sizeof buf));
    return 0;
}
