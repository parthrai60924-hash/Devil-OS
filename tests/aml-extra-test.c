#include "aml.h"
#include <assert.h>
#include <string.h>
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
    unsigned char strings[]={0x08,'S','T','R','0',0x0d,'A','C','P','I',0,
        0x14,0x0b,'S','T','R','M',0,0xa4,0x0d,'o','k',0};
    assert(aml_load(&ns,strings,sizeof(strings)));
    assert(aml_eval(&ns,"STR0",0,0,&v)&&v.is_string&&v.string_length==4&&!strcmp(v.string,"ACPI"));
    assert(aml_eval(&ns,"STRM",0,0,&v)&&v.is_string&&v.string_length==2&&!strcmp(v.string,"ok"));
    unsigned char unterminated[]={0x08,'B','A','D','0',0x0d,'x'};
    assert(!aml_load(&ns,unterminated,sizeof(unterminated)));
    unsigned char oversized[5+2+AML_MAX_STRING];
    oversized[0]=0x08;oversized[1]='L';oversized[2]='O';oversized[3]='N';oversized[4]='G';oversized[5]=0x0d;
    for(unsigned i=6;i<sizeof(oversized);i++)oversized[i]='x';
    assert(!aml_load(&ns,oversized,sizeof(oversized)));
    unsigned char find_bits[]={0x14,0x0c,'F','S','L','0',0,0xa4,0x81,0x0b,0x05,0x40,0,
        0x14,0x0c,'F','S','R','0',0,0xa4,0x82,0x0b,0x05,0x40,0};
    assert(aml_load(&ns,find_bits,sizeof(find_bits)));
    assert(aml_eval(&ns,"FSL0",0,0,&v)&&v.item[0]==15);
    assert(aml_eval(&ns,"FSR0",0,0,&v)&&v.item[0]==1);
    unsigned char to_int[]={0x14,0x0f,'H','E','X','0',0,0xa4,0x99,0x0d,'0','x','2','a',0,0,
        0x14,0x0e,'D','E','C','0',0,0xa4,0x99,0x0d,'1','2','3',0,0};
    assert(aml_load(&ns,to_int,sizeof(to_int)));
    assert(aml_eval(&ns,"HEX0",0,0,&v)&&v.item[0]==42);
    assert(aml_eval(&ns,"DEC0",0,0,&v)&&v.item[0]==123);
    unsigned char buffers[]={0x08,'B','U','F','0',0x11,0x05,0x0a,4,0x2a,0x01,
        0x14,0x0f,'B','I','N','T',0,0xa4,0x99,0x11,0x05,0x0a,4,0x2a,0x01,0};
    assert(aml_load(&ns,buffers,sizeof(buffers)));
    assert(aml_eval(&ns,"BUF0",0,0,&v)&&v.is_buffer&&v.buffer_length==4&&v.buffer[0]==0x2a&&v.buffer[1]==1&&v.buffer[3]==0);
    assert(aml_eval(&ns,"BINT",0,0,&v)&&v.item[0]==0x12a);
    unsigned char bad_to_int[]={0x14,0x0d,'B','A','D','I',0,0xa4,0x99,0x0d,'1','x',0,0};
    assert(aml_load(&ns,bad_to_int,sizeof(bad_to_int)));
    assert(!aml_eval(&ns,"BADI",0,0,&v));
    unsigned char compare[]={0x14,0x0b,'G','E','Q','0',2,0xa4,0x92,0x95,0x68,0x69,
        0x14,0x0b,'L','E','Q','0',2,0xa4,0x92,0x94,0x68,0x69,
        0x14,0x0b,'N','E','Q','0',2,0xa4,0x92,0x93,0x68,0x69};
    assert(aml_load(&ns,compare,sizeof(compare)));
    uint64_t pair[]={7,7};
    assert(aml_eval(&ns,"GEQ0",pair,2,&v)&&v.item[0]==UINT64_MAX);
    assert(aml_eval(&ns,"LEQ0",pair,2,&v)&&v.item[0]==UINT64_MAX);
    assert(aml_eval(&ns,"NEQ0",pair,2,&v)&&v.item[0]==0);
    pair[0]=9;pair[1]=7;
    assert(aml_eval(&ns,"GEQ0",pair,2,&v)&&v.item[0]==UINT64_MAX);
    assert(aml_eval(&ns,"LEQ0",pair,2,&v)&&v.item[0]==0);
    assert(aml_eval(&ns,"NEQ0",pair,2,&v)&&v.item[0]==UINT64_MAX);
    unsigned char bcd[]={0x14,0x0c,'T','B','C','D',0,0xa4,0x5b,0x29,0x0a,123,0,
        0x14,0x0d,'F','B','C','D',0,0xa4,0x5b,0x28,0x0b,0x23,0x01,0};
    assert(aml_load(&ns,bcd,sizeof(bcd)));
    assert(aml_eval(&ns,"TBCD",0,0,&v)&&v.item[0]==0x123);
    assert(aml_eval(&ns,"FBCD",0,0,&v)&&v.item[0]==123);
    unsigned char bad_bcd[]={0x14,0x0d,'B','B','C','D',0,0xa4,0x5b,0x28,0x0b,0xaf,0x12,0};
    assert(aml_load(&ns,bad_bcd,sizeof(bad_bcd)));
    assert(!aml_eval(&ns,"BBCD",0,0,&v));
    puts("Additional AML arithmetic, logic, strings, buffers, conversion, comparisons, BCD, and bit-scan opcodes passed.");
}
