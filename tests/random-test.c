#include <assert.h>
#include <string.h>
#include "random.h"
typedef struct {unsigned calls,fail_until,fail_after;} fixture;
static int word(void *p,uint64_t *out){
    fixture *f=p;f->calls++;
    if(f->calls<=f->fail_until||(f->fail_after&&f->calls>f->fail_after))return 0;
    *out=UINT64_C(0x0807060504030201);return 1;
}
int main(void){
    uint8_t out[19];fixture f={.fail_until=2};
    assert(random_fill_words(out,19,word,&f)&&f.calls==5);
    for(unsigned i=0;i<19;i++)assert(out[i]==i%8+1);
    f=(fixture){.fail_after=1};memset(out,255,sizeof out);
    assert(!random_fill_words(out,19,word,&f)&&f.calls==11);
    for(unsigned i=0;i<19;i++)assert(out[i]==0);
    return 0;
}
