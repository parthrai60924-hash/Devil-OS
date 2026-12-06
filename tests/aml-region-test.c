#include <assert.h>
#include <stdio.h>
#include "aml.h"
static aml_namespace ns;
typedef struct {uint8_t data[4];unsigned reads,writes;int allow;} fixture;
static int rd(void *p,unsigned space,uint64_t addr,uint8_t *v){
    fixture *f=p;if(!f->allow||space!=1||addr<256||addr>=260)return 0;
    *v=f->data[addr-256];f->reads++;return 1;
}
static int wr(void *p,unsigned space,uint64_t addr,uint8_t v){
    fixture *f=p;if(!f->allow||space!=1||addr<256||addr>=260)return 0;
    f->data[addr-256]=v;f->writes++;return 1;
}
static const uint8_t code[]={
    0x5b,0x80,'R','E','G','0',1,0x0b,0,1,0x0a,4,
    0x5b,0x81,18,'R','E','G','0',1,0,3,'F','O','O','0',5,'B','A','R','0',8,
    0x14,18,'S','E','T','0',0,0x70,0x0a,3,'F','O','O','0',0xa4,'F','O','O','0',
    0x14,0x11,'B','U','F','M',0,0xa4,0x99,0x11,0x07,'F','O','O','0',0x2a,0x01,0
};
int main(void){
    aml_value v;fixture f={{0xa5,0x42,0,0},0,0,1};aml_region_io io={&f,rd,wr};
    assert(aml_load(&ns,code,sizeof code));
    assert(!aml_eval(&ns,"FOO0",0,0,&v)&&!f.writes);
    aml_bind_region_io(&ns,&io);
    assert(aml_eval(&ns,"FOO0",0,0,&v)&&v.item[0]==20);
    assert(aml_eval(&ns,"BAR0",0,0,&v)&&v.item[0]==0x42);
    assert(aml_eval(&ns,"SET0",0,0,&v)&&v.item[0]==3&&f.data[0]==0x1d&&f.writes==1);
    f.reads=0;
    assert(aml_eval(&ns,"BUFM",0,0,&v)&&v.item[0]==0x12a&&f.reads==1);
    f.allow=0;assert(!aml_eval(&ns,"SET0",0,0,&v)&&f.writes==1);
    assert(!aml_load(&ns,code,sizeof code-1)&&!ns.count);
    static const uint8_t bad[]={0x5b,0x80,'R','E','G','0',1,0x0b,0xff,0xff,0x0a,2};
    assert(!aml_load(&ns,bad,sizeof bad)&&!ns.count);
    puts("AML restricted OperationRegion and Field callback tests passed.");
}
