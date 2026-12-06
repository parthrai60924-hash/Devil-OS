#include "p256.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);fails++;} } while(0)
static void hex(unsigned char *out,const char *s){unsigned x;while(*s){sscanf(s,"%2x",&x);*out++=(unsigned char)x;s+=2;}}
int main(void){
 uint8_t k[32]={0},o[65],g[65],two[65],n[32];
 hex(g,"046b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c2964fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5");
 hex(two,"047cf27b188d034f7e8a52380304b51ac3c08969e277f21b35a60b48fc4766997807775510db8ed040293d9ac69f7430dbba7dade63ce982299e04b79d227873d1");
 hex(n,"ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551");
 CHECK(p256_validate(g));CHECK(!p256_base_mul_public(o,k));k[31]=1;
 CHECK(p256_base_mul_public(o,k)&&memcmp(o,g,65)==0);k[31]=2;
 CHECK(p256_base_mul_public(o,k)&&memcmp(o,two,65)==0);
 CHECK(p256_mul_public(o,k,g)&&memcmp(o,two,65)==0);
 CHECK(p256_validate(o));CHECK(!p256_base_mul_public(o,n));n[31]--;
 CHECK(p256_base_mul_public(o,n));CHECK(memcmp(o+1,g+1,32)==0);CHECK(memcmp(o+33,g+33,32)!=0);
 g[64]^=1;CHECK(!p256_validate(g));CHECK(!p256_mul_public(o,k,g));
 g[0]=2;CHECK(!p256_validate(g));CHECK(!p256_validate(NULL));
 memset(g,255,65);g[0]=4;CHECK(!p256_validate(g));
 if(!fails)puts("P-256 reference tests passed");
 return !!fails;
}
