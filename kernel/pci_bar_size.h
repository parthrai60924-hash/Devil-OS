#ifndef DEVIL_PCI_BAR_SIZE_H
#define DEVIL_PCI_BAR_SIZE_H
#include <stdint.h>
/* Decode a conventional 32-bit memory BAR probe response. Reject malformed
 * masks, mismatched attributes, unassigned or misaligned addresses. */
static inline uint64_t pci_bar32_decode(uint32_t original,uint32_t response){
    if((original&7u)||original==UINT32_MAX||response==UINT32_MAX||
       (original&15u)!=(response&15u))return 0;
    uint32_t base=original&~15u,mask=response&~15u;
    if(!base||!mask)return 0;
    uint32_t size=~mask+1u;
    if(size<16u||(size&(size-1u))||mask!=~(size-1u)||
       (base&(size-1u))||(uint64_t)base+size>UINT64_C(0x100000000))return 0;
    return size;
}
#endif
