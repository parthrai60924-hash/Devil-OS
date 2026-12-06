#include "aml.h"
#include <assert.h>
#include <stdio.h>
static aml_namespace ns;
int main(void){
    aml_value v;
    unsigned char div[]={0x14,0x0e,'D','I','V','0',0,0xa4,0x78,0x0a,9,0x0a,2,0,0};
    assert(aml_load(&ns,div,sizeof(div)));assert(aml_eval(&ns,"DIV0",0,0,&v)&&v.item[0]==4);
    div[12]=0;assert(aml_load(&ns,div,sizeof(div)));assert(!aml_eval(&ns,"DIV0",0,0,&v));
    unsigned char logic[]={0x14,0x0b,'L','O','G','0',0,0xa4,0x90,1,0x92,0};
    assert(aml_load(&ns,logic,sizeof(logic)));assert(aml_eval(&ns,"LOG0",0,0,&v)&&v.item[0]==UINT64_MAX);
    unsigned char inc[]={0x14,0x0d,'I','N','C','0',0,0x70,1,0x60,0x75,0x60,0xa4,0x60};
    assert(aml_load(&ns,inc,sizeof(inc)));assert(aml_eval(&ns,"INC0",0,0,&v)&&v.item[0]==2);
    unsigned char no_return[]={0x14,0x07,'V','O','I','D',0,0xa3};
    assert(aml_load(&ns,no_return,sizeof(no_return)));
    assert(aml_eval(&ns,"VOID",0,0,&v)&&v.count==1&&!v.is_package&&v.item[0]==0);
    puts("Additional AML arithmetic and logical opcodes passed.");
}
