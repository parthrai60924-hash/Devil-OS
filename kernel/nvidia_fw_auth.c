#include "nvidia_fw_auth.h"
#include "wifi_sha256.h"
int nvidia_fw_authenticate(const nvidia_fw_pin *pin,const uint8_t *image,size_t bytes){
    if(!pin||!image||!bytes||bytes!=pin->bytes||bytes>(96u<<20))return 0;
    uint8_t digest[32];
    wifi_sha256(image,bytes,digest);
    uint8_t diff=0;
    for(unsigned i=0;i<32;i++)diff|=(uint8_t)(digest[i]^pin->sha256[i]);
    return diff==0;
}
int nvidia_fw_authenticate_set(const nvidia_fw_pin *pins,const uint8_t *const *images,
    const size_t *sizes,unsigned count){
    if(!pins||!images||!sizes||!count||count>16)return 0;
    int ok=1;
    for(unsigned i=0;i<count;i++)if(!nvidia_fw_authenticate(&pins[i],images[i],sizes[i]))ok=0;
    return ok;
}
