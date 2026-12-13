#include "spirv.h"
/* Bounded single-block lowering. Reject unrecognized instructions, types,
 * duplicate definitions and unsupported side effects before publication. */
enum sp_kind { SP_NONE,SP_IMPORT,SP_VOID,SP_FN,SP_FLOAT,SP_VECTOR,SP_INPTR,
 SP_OUTPTR,SP_INPUT,SP_OUTPUT,SP_CONSTANT,SP_VALUE,SP_MAIN,SP_LABEL };
typedef struct { unsigned char kind,location; unsigned char lane[4]; uint32_t bits; } sp_id;
static int sp_string(const uint32_t *w,unsigned n){
 for(unsigned i=0;i<n;i++)for(unsigned j=0;j<4;j++)
  if(!((w[i]>>(8*j))&255u))return i+1==n;
 return 0;
}
int devil_spv_import(const uint32_t *w,size_t count,devil_spv_fragment *out){
 if(!w||!out||count<5||count>4096||w[0]!=0x07230203||w[1]!=0x10000||
    w[3]<2||w[3]>128||w[4])return 0;
 sp_id ids[128]={0};
 unsigned bound=w[3],entry=0,in=0,dst=0,stored=0,phase=0,mode=0,cap=0,mem=0;
 unsigned iface[2]={0},locations=0;
#define ID(x) ((x)>0&&(x)<bound)
#define IS(x,k) (ID(x)&&ids[x].kind==(k))
#define DEF(x,k) do { if(!IS(x,SP_NONE))return 0; ids[x].kind=(k); } while(0)
#define REQUIRE(x) do { if(!(x))return 0; } while(0)
 for(size_t at=5;at<count;){
  const uint32_t *p=w+at;
  unsigned n=p[0]>>16,op=p[0]&65535u;
  if(!n||n>count-at||phase==5)return 0;
  at+=n;
  if(phase==1&&op!=248)return 0;
  if(phase==3&&op!=253)return 0;
  if(phase==4&&op!=56)return 0;
  if(phase==2&&op!=61&&op!=79&&op!=80&&op!=62)return 0;
  switch(op){
  case 17: REQUIRE(n==2&&p[1]==1&&!cap);cap=1;break;
  case 11:
   REQUIRE(n==6&&p[2]==0x4c534c47&&p[3]==0x6474732e&&p[4]==0x3035342e&&!p[5]);
   DEF(p[1],SP_IMPORT);break;
  case 14: REQUIRE(n==3&&!p[1]&&p[2]==1&&!mem);mem=1;break;
  case 15:
   REQUIRE((n==6||n==7)&&!entry&&p[1]==4&&ID(p[2])&&p[3]==0x6e69616d&&!p[4]&&ID(p[5]));
   entry=p[2];iface[0]=p[5];
   if(n==7){REQUIRE(ID(p[6])&&p[6]!=p[5]);iface[1]=p[6];}
   break;
  case 16: REQUIRE(n==3&&entry&&p[1]==entry&&(p[2]==7||p[2]==8)&&!mode);mode=p[2];break;
  case 3: REQUIRE(n==3&&p[1]==2);break;
  case 5: REQUIRE(n>=3&&ID(p[1])&&sp_string(p+2,n-2));break;
  case 71:
   REQUIRE(n==4&&ID(p[1])&&p[2]==30&&!p[3]&&!ids[p[1]].location);
   ids[p[1]].location=1;locations++;break;
  case 19: REQUIRE(n==2);DEF(p[1],SP_VOID);break;
  case 33: REQUIRE(n==3&&IS(p[2],SP_VOID));DEF(p[1],SP_FN);break;
  case 22: REQUIRE(n==3&&p[2]==32);DEF(p[1],SP_FLOAT);break;
  case 23: REQUIRE(n==4&&IS(p[2],SP_FLOAT)&&p[3]==4);DEF(p[1],SP_VECTOR);break;
  case 32:
   REQUIRE(n==4&&IS(p[3],SP_VECTOR)&&(p[2]==1||p[2]==3));
   DEF(p[1],p[2]==1?SP_INPTR:SP_OUTPTR);break;
  case 59:
   REQUIRE(n==4);
   if(p[3]==1){REQUIRE(!in&&IS(p[1],SP_INPTR));DEF(p[2],SP_INPUT);in=p[2];}
   else{REQUIRE(p[3]==3&&!dst&&IS(p[1],SP_OUTPTR));DEF(p[2],SP_OUTPUT);dst=p[2];}
   break;
  case 43:
   REQUIRE(n==4&&IS(p[1],SP_FLOAT)&&(p[3]&0x7f800000u)!=0x7f800000u);
   DEF(p[2],SP_CONSTANT);ids[p[2]].bits=p[3];break;
  case 44: case 80:
   REQUIRE(n==7&&IS(p[1],SP_VECTOR)&&phase==(op==44?0u:2u));
   for(unsigned j=0;j<4;j++)REQUIRE(IS(p[3+j],SP_CONSTANT));
   DEF(p[2],SP_VALUE);
   for(unsigned j=0;j<4;j++)ids[p[2]].lane[j]=(unsigned char)p[3+j];
   break;
  case 54:
   REQUIRE(n==5&&!phase&&IS(p[1],SP_VOID)&&p[2]==entry&&!p[3]&&IS(p[4],SP_FN));
   DEF(p[2],SP_MAIN);phase=1;break;
  case 248: REQUIRE(n==2&&phase==1);DEF(p[1],SP_LABEL);phase=2;break;
  case 61:
   REQUIRE(n==4&&phase==2&&IS(p[1],SP_VECTOR)&&IS(p[3],SP_INPUT));
   DEF(p[2],SP_VALUE);
   for(unsigned j=0;j<4;j++)ids[p[2]].lane[j]=(unsigned char)(128+j);
   break;
  case 79:
   REQUIRE(n==9&&phase==2&&IS(p[1],SP_VECTOR)&&IS(p[3],SP_VALUE)&&IS(p[4],SP_VALUE));
   DEF(p[2],SP_VALUE);
   for(unsigned j=0;j<4;j++){
    unsigned k=p[5+j];REQUIRE(k<8);
    ids[p[2]].lane[j]=ids[p[3+k/4]].lane[k%4];
   }
   break;
  case 62: REQUIRE(n==3&&phase==2&&IS(p[1],SP_OUTPUT)&&IS(p[2],SP_VALUE));
   stored=p[2];phase=3;break;
  case 253: REQUIRE(n==1&&phase==3);phase=4;break;
  case 56: REQUIRE(n==1&&phase==4);phase=5;break;
  default:return 0;
  }
 }
 REQUIRE(phase==5&&cap&&mem&&mode&&ids[dst].location&&locations==1u+!!in);
 REQUIRE(!in||ids[in].location);
 REQUIRE((iface[0]==dst&&iface[1]==in)||(iface[0]==in&&iface[1]==dst));
 devil_spv_fragment result={0};
 for(unsigned j=0;j<4;j++){
  unsigned k=ids[stored].lane[j];
  if(k>=128)result.source[j]=(unsigned char)(k-127);
  else result.bits[j]=ids[k].bits;
 }
 *out=result;
 return 1;
#undef ID
#undef IS
#undef DEF
#undef REQUIRE
}

/* Round a positive binary32 fraction to UNORM8 using its significand. */
static unsigned sp_byte(uint32_t bits){
 if(bits>>31)return 0;
 unsigned exp=bits>>23;
 if(exp>=127)return 255;
 if(exp<118)return 0;
 uint64_t scaled=(uint64_t)((bits&0x7fffff)|0x800000)*255;
 unsigned shift=150-exp;
 return (unsigned)((scaled+(1ULL<<(shift-1)))>>shift);
}
uint32_t devil_spv_shade(void *data,uint32_t rgb,uint32_t tex){
 (void)tex;
 const devil_spv_fragment *s=data;
 if(!s)return 0;
 unsigned rgba[5]={0,rgb>>16&255,rgb>>8&255,rgb&255,255};
 uint32_t result=0;
 for(unsigned i=0;i<3;i++){
  unsigned k=s->source[i];
  if(k>4)return 0;
  result=(result<<8)|(k?rgba[k]:sp_byte(s->bits[i]));
 }
 return result;
}
unsigned devil_spv_gfx1010(const devil_spv_fragment *s,uint32_t *out,unsigned cap){
 if(!s||!out||cap<11)return 0;
 for(unsigned i=0;i<4;i++)if(s->source[i])return 0;
 for(unsigned i=0;i<4;i++){
  out[2*i]=0x7e0002ffu|(i<<17); /* v_mov_b32_e32 vN, literal */
  out[2*i+1]=s->bits[i];
 }
 out[8]=0xf800180fu;out[9]=0x03020100u; /* exp mrt0 v0..v3 done vm */
 out[10]=0xbf810000u; /* s_endpgm */
 return 11;
}
