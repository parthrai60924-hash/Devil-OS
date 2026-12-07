#include "nvidia_firmware_profile.h"
#include <assert.h>
int main(void){
    assert(nvidia_fw_family_for(0x1b80)==NVIDIA_FW_LEGACY);
    assert(nvidia_fw_family_for(0x1db4)==NVIDIA_FW_LEGACY);
    assert(nvidia_fw_family_for(0x1e04)==NVIDIA_FW_GSP);
    assert(nvidia_fw_family_for(0x2204)==NVIDIA_FW_GSP);
    assert(nvidia_fw_family_for(0x2684)==NVIDIA_FW_GSP);
    assert(nvidia_fw_family_for(0xffff)==NVIDIA_FW_UNKNOWN);
    return 0;
}
