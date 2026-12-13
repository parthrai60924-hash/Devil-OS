#include "spirv.h"
#include "soft3d.h"
#include "spirv_demo.inc"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t pixels[4096],depth[4096];
static void write_file(const char *path,const void *data,size_t bytes){
 FILE *f=fopen(path,"wb");assert(f);
 assert(fwrite(data,1,bytes,f)==bytes);assert(!fclose(f));
}
int main(int argc,char **argv){
 assert(soft3d_demo(pixels,depth,4096));
 devil_spv_fragment s;
 size_t n=sizeof(sp_demo)/4;
 assert(devil_spv_import(sp_demo,n,&s));
 assert(devil_spv_shade(&s,0x123456,0)==0x563412);
 uint32_t code[11]={0};
 assert(!devil_spv_gfx1010(&s,code,11));
 for(size_t i=0;i<n;i++)assert(!devil_spv_import(sp_demo,i,&s));
 uint32_t bad[sizeof(sp_demo)/4];
 for(size_t i=0;i<n;i++){
  memcpy(bad,sp_demo,sizeof bad);bad[i]=0xffffffff;
  devil_spv_fragment tmp;
  (void)devil_spv_import(bad,n,&tmp);
 }
 memcpy(bad,sp_demo,sizeof bad);bad[n-6]=8;
 assert(!devil_spv_import(bad,n,&s)&&devil_spv_shade(&s,0x123456,0)==0x563412);
 if(argc==1)return 0;
 assert(argc==5);
 write_file(argv[3],sp_demo,sizeof sp_demo);
 for(int i=1;i<=2;i++){
  FILE *f=fopen(argv[i],"rb");assert(f);
  uint32_t module[4096];
  size_t bytes=fread(module,1,sizeof module,f);
  assert(feof(f)&&bytes%4==0);fclose(f);
  assert(devil_spv_import(module,bytes/4,&s));
  if(i==2){
   assert(devil_spv_shade(&s,0xff2277,0)==0x7722ff);
   continue;
  }
  assert(devil_spv_shade(&s,0,0)==0x4080bf);
  assert(!devil_spv_gfx1010(&s,code,10)&&!code[0]);
  assert(devil_spv_gfx1010(&s,code,11)==11);
  assert(code[1]==0x3e800000&&code[3]==0x3f000000&&code[5]==0x3f400000&&code[7]==0x3f800000);
  write_file(argv[4],code,sizeof code);
 }
 return 0;
}
