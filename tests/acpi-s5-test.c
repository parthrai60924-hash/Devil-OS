#include <assert.h>
#include "acpi_power.h"
int main(void){
    unsigned a=99,b=99;
    uint8_t good[]={8,0x5c,'_','S','5','_',0x12,6,2,0x0a,5,0x0a,6};
    assert(acpi_static_s5(good,sizeof good,&a,&b)&&a==5&&b==6);
    assert(!acpi_static_s5(good,sizeof good-1,&a,&b));
    good[10]=9;assert(!acpi_static_s5(good,sizeof good,&a,&b));
    uint8_t simple[]={8,'_','S','5','_',0x12,4,2,0,1};
    assert(acpi_static_s5(simple,sizeof simple,&a,&b)&&a==0&&b==1);
    return 0;
}
