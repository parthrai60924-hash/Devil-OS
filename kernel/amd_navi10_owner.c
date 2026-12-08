#include "amd_navi10_owner.h"
#include "amd_navi10_fw_boot.h"
#include "mmio.h"
static amd_navi10_owner_handoff handoff;
static unsigned published,claimed,installed;
static int same(const pci_device_t *a,const pci_device_t *b){
 return a->bus==b->bus&&a->slot==b->slot&&a->function==b->function&&
 a->vendor_id==b->vendor_id&&a->device_id==b->device_id&&
 a->revision==b->revision&&a->class_code==b->class_code;
}
int amd_navi10_owner_publish(const amd_navi10_owner_handoff *p){
 if(!p||published||claimed||p->device.vendor_id!=0x1002||
 p->device.device_id!=0x731f||p->device.class_code!=3||
 !p->attest||!p->bar5_base||(p->bar5_base&4095)||
 p->bar5_bytes<0x40000||p->bar5_bytes>0x1000000||
 (p->bar5_bytes&(p->bar5_bytes-1))||
 (p->bar5_base&(p->bar5_bytes-1))||
 p->bar5_base>UINT64_MAX-p->bar5_bytes||
 (p->policy!=AMD_OWNER_PSP&&p->policy!=AMD_OWNER_DIRECT)||
 (p->policy==AMD_OWNER_PSP&&!p->resources.psp_load)||
 (p->policy==AMD_OWNER_DIRECT&&p->resources.psp_load))return 0;
 handoff=*p;published=1;return 1;
}
int amd_navi10_owner_claim(const pci_device_t *d,const amd_navi10_info *info,amd_navi10_engine_resources *out){
 if(!published||claimed||!d||!info||!out||!same(d,&handoff.device)||
 info->register_base!=handoff.bar5_base||!info->vram_mib)return 0;
 int attested=handoff.attest(handoff.resources.cookie,d,handoff.policy);
 if(attested<0){*out=handoff.resources;claimed=1;return -1;}
 if(attested!=1)return 0;
 *out=handoff.resources;
 claimed=1;
 if(handoff.policy==AMD_OWNER_DIRECT){
  amd_navi10_fw_blob blobs[AMD_UCODE_COUNT];
  if(!amd_navi10_fw_copy_verified(blobs)||!(pci_read_command(d)&2u))return -1;
  /* Native BAR mapping, never accept caller's mock register transport. */
  if(out->ucode.read||out->ucode.write)return -1;
  for(unsigned i=0;i<AMD_UCODE_COUNT;i++){
   out->images[i].blob=blobs[i].data;out->images[i].blob_bytes=blobs[i].bytes;
   if(!out->images[i].pinned_cpu||out->images[i].pinned_bytes<blobs[i].bytes)return -1;
  }
  out->ucode.bar5=mmio_map_boot_window(handoff.bar5_base,(unsigned)handoff.bar5_bytes);
  if(!out->ucode.bar5)return -1;
  out->ucode.bar_bytes=handoff.bar5_bytes;
 }
 claimed=1;
 return 1;
}
int amd_navi10_owner_install(void){
 if(installed)return 1;
 if(!amd_navi10_engine_install_provider(amd_navi10_owner_claim))return 0;
 installed=1;return 1;
}
