#include "acpi_power.h"
static int aml_integer(const uint8_t *p,size_t n,unsigned *v,size_t *used){
    if(!n)return 0;
    if(p[0]==0||p[0]==1){*v=p[0];*used=1;return 1;}
    unsigned bytes=p[0]==0x0a?1:p[0]==0x0b?2:p[0]==0x0c?4:0;
    if(!bytes||n<1+bytes)return 0;
    unsigned x=0;for(unsigned i=0;i<bytes;i++)x|=(unsigned)p[i+1]<<(8*i);
    *v=x;*used=bytes+1;return 1;
}
int acpi_static_s5(const uint8_t *p,size_t n,unsigned *a,unsigned *b){
    if(!p||!a||!b)return 0;
    unsigned found=0,ta=0,tb=0;
    for(size_t i=0;i<n;i++){
        if(p[i]!=8)continue; /* NameOp */
        size_t j=i+1;if(j<n&&p[j]==0x5c)j++;
        if(n-j<6||p[j]!='_'||p[j+1]!='S'||p[j+2]!='5'||p[j+3]!='_'||p[j+4]!=0x12)continue;
        j+=5;unsigned follow=p[j]>>6,sz=follow+1;
        if(n-j<sz)return 0;
        size_t len=follow?(p[j]&15):(p[j]&63);
        if(follow&&(p[j]&0x30))return 0;
        for(unsigned k=0;k<follow;k++)len|=(size_t)p[j+1+k]<<(4+8*k);
        if(len<=sz||len>n-j)return 0;
        size_t end=j+len;j+=sz;
        if(p[j++]<2)return 0;
        unsigned x,y;size_t used;
        if(!aml_integer(p+j,end-j,&x,&used))return 0;
        j+=used;
        if(!aml_integer(p+j,end-j,&y,&used)||x>7||y>7)return 0;
        if(found++)return 0; /* ambiguous definition */
        ta=x;tb=y;
    }
    if(found!=1)return 0;
    *a=ta;*b=tb;return 1;
}
