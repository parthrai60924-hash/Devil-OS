#include <assert.h>
#include <stdio.h>
#include "aml.h"
static aml_namespace ns;
static const uint8_t program[]={
    0x08,'V','A','L','0',0x0a,5,
    0x10,44,'_','S','B','_',
        0x5b,0x82,37,'D','E','V','0',
        0x08,'V','A','L','0',0x0a,9,
        0x14,11,'G','E','T','0',0,0xa4,'V','A','L','0',
        0x14,12,'R','O','O','T',0,0xa4,0x5c,'V','A','L','0',
    0x14,22,'R','E','F','0',0,0xa4,0x5c,0x2f,3,'_','S','B','_','D','E','V','0','G','E','T','0'
};
int main(void){
    aml_value v;assert(aml_load(&ns,program,sizeof program));
    assert(aml_eval(&ns,"VAL0",0,0,&v)&&v.item[0]==5);
    assert(aml_eval_path(&ns,"_SB_DEV0GET0",3,0,0,&v)&&v.item[0]==9);
    assert(aml_eval_path(&ns,"_SB_DEV0ROOT",3,0,0,&v)&&v.item[0]==5);
    assert(aml_eval(&ns,"REF0",0,0,&v)&&v.item[0]==9);
    assert(!aml_eval_path(&ns,"_SB_DEV0",2,0,0,&v));
    const uint8_t extra[]={0x10,0x0f,'_','S','B','_',0x08,'N','E','W','0',0x5c,'V','A','L','0'};
    assert(aml_load_table(&ns,extra,sizeof(extra)));
    assert(aml_eval_path(&ns,"_SB_NEW0",2,0,0,&v)&&v.item[0]==5);
    const uint8_t broken[]={8,'T','E','M','P',1,8,'V','A','L','0',0};
    unsigned original=ns.count;
    assert(!aml_load_table(&ns,broken,sizeof(broken))&&ns.count==original);
    assert(!aml_eval(&ns,"TEMP",0,0,&v)&&aml_eval(&ns,"REF0",0,0,&v)&&v.item[0]==9);
    assert(!aml_load(&ns,program,sizeof program-1)&&!ns.count);
    static const uint8_t escape[]={0x08,0x5e,'N','A','M','0',1};
    assert(!aml_load(&ns,escape,sizeof escape)&&!ns.count);
    puts("AML bounded Scope/Device namespace, root and multi-segment references passed.");
}
