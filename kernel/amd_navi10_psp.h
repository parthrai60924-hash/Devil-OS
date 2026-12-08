#ifndef DEVIL_AMD_NAVI10_PSP_H
#define DEVIL_AMD_NAVI10_PSP_H
#include <stdint.h>
#include <stddef.h>
/* PSP 11 GPCOM transport for an exclusively owned, already initialized
 * secure OS, kernel ring and TMR. All addresses are GPU MC addresses,
 * not CPU physical addresses. Caller pins and synchronizes every buffer,
 * serializes requests, and attests no outstanding commands. */
typedef struct {
 volatile uint32_t *ring,*cmd,*fence,*wptr;
 uint64_t ring_va,cmd_va,fence_va;
 unsigned cursor,sequence,fault;
 void *ctx;
 int (*ready)(void *);
 int (*sync)(void *,int);
 void (*delay_us)(void *,unsigned);
} amd_navi10_psp;
typedef struct {uint64_t address;uint32_t bytes,type;} amd_navi10_psp_image;
/* Submit vendor-authenticated LOAD_IP_FW via GPCOM, no direct fallback.
 * 1 confirmed by PSP, 0 clean rejection before publication,
 * -1 fault: retain memory, no further commands until reset. */
int amd_navi10_psp_load(amd_navi10_psp *,const amd_navi10_psp_image *,uint64_t *);
/* SETUP_TMR for a dedicated, pinned VRAM region with known MC address.
 * Caller must reserve it exclusively; no active PSP TMR may be replaced.
 * Size must be platform-derived, and aligned to a page. */
int amd_navi10_psp_setup_tmr(amd_navi10_psp *,uint64_t,uint32_t);
#endif
