#ifndef DEVIL_NVIDIA_FIRMWARE_PROFILE_H
#define DEVIL_NVIDIA_FIRMWARE_PROFILE_H
#include <stdint.h>
/* Firmware family selection only. No binary authentication or GPU upload.
 * GSP starts with Turing: NVIDIA open kernel modules README.
 * Earlier devices require a separate legacy initialization backend. */
enum nvidia_fw_family { NVIDIA_FW_UNKNOWN, NVIDIA_FW_LEGACY, NVIDIA_FW_GSP };
static inline enum nvidia_fw_family nvidia_fw_family_for(uint16_t id){
    switch(id){
        case 0x1b80: case 0x1db4: return NVIDIA_FW_LEGACY;
        case 0x1e04: case 0x2204: case 0x2684: return NVIDIA_FW_GSP;
        default:return NVIDIA_FW_UNKNOWN;
    }
}
#endif
