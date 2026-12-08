#include "amd_navi10_fw_boot.h"
#include "wifi_sha256.h"
#ifdef DEVIL_EMBED_AMD_FW
#include "amd_fw_generated.h"
#endif
static amd_navi10_fw_claim owner;
static int attempted;
int amd_navi10_fw_register_owner(amd_navi10_fw_claim fn){
    if(!fn||owner||attempted)return 0;
    owner=fn;return 1;
}
int amd_navi10_fw_dispatch(amd_navi10_fw_claim claim,const pci_device_t *d,
    const amd_navi10_info *info,const amd_navi10_fw_blob b[AMD_UCODE_COUNT]){
    if(!claim||!d||!info||!b||d->vendor_id!=0x1002||d->device_id!=0x731f||
       d->class_code!=3||!info->register_base||!info->vram_mib)return 0;
    for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
        if(!b[i].data||!b[i].sha256||b[i].bytes<44||b[i].bytes>16u*1024u*1024u)return 0;
        uint8_t digest[32],diff=0;wifi_sha256(b[i].data,b[i].bytes,digest);
        for(unsigned k=0;k<32;k++)diff|=digest[k]^b[i].sha256[k];
        if(diff)return 0;
    }
    amd_navi10_ucode_io io={0};
    amd_navi10_ucode_image im[AMD_UCODE_COUNT]={{0}};
    /* Claim is responsible for all resource lifetime, even on failure.
     * It must never take over an active display or bypass PSP policy. */
    int claimed=claim(d,info,b,&io,im);
    if(claimed!=1)return claimed<0?-1:0;
    for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
        im[i].blob=b[i].data;im[i].blob_bytes=b[i].bytes;
    }
    return amd_navi10_load_ucode(&io,im);
}
int amd_navi10_fw_boot(const pci_device_t *d,const amd_navi10_info *info){
#ifdef DEVIL_EMBED_AMD_FW
    if(!owner||attempted)return 0;
    attempted=1;
    return amd_navi10_fw_dispatch(owner,d,info,amd_embedded_fw);
#else
    (void)d;(void)info;
    return 0;
#endif
}

const amd_navi10_fw_blob *amd_navi10_fw_embedded(void){
#ifdef DEVIL_EMBED_AMD_FW
 return amd_embedded_fw;
#else
 return 0;
#endif
}

int amd_navi10_fw_embedded(amd_navi10_fw_blob out[AMD_UCODE_COUNT]){
#ifdef DEVIL_EMBED_AMD_FW
 if(!out)return 0;
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
  const amd_navi10_fw_blob *b=&amd_embedded_fw[i];
  if(!b->data||!b->sha256||b->bytes<44||b->bytes>16u*1024u*1024u)return 0;
  uint8_t digest[32],diff=0;wifi_sha256(b->data,b->bytes,digest);
  for(unsigned j=0;j<32;j++)diff|=digest[j]^b->sha256[j];
  if(diff)return 0;
 }
 for(unsigned i=0;i<AMD_UCODE_COUNT;i++)out[i]=amd_embedded_fw[i];
 return 1;
#else
 (void)out;return 0;
#endif
}
