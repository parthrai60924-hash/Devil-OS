#ifndef DEVIL_AMD_NAVI10_RING_H
#define DEVIL_AMD_NAVI10_RING_H
#include <stdint.h>
/* PM4 command ring for the AMD gfx10 (Navi10) command processor.
 * Packet encodings follow the public PM4 type-3 format. The hardware register
 * map (ring base, rptr, wptr/doorbell) is NOT hard-coded here: the trusted
 * owner supplies read_rptr and commit_wptr callbacks. Exercised against a mock
 * consumer only; not verified on silicon, and it does not bring the engine up. */
enum { PM4_IT_NOP=0x10, PM4_IT_WRITE_DATA=0x37, PM4_IT_INDIRECT_BUFFER=0x3f };
typedef struct {
    volatile uint32_t *mem;       /* ring storage, caller-pinned and zero-initialized */
    uint32_t dwords;              /* power of two, 64..1048576 */
    uint32_t wptr;                /* next dword to write (not yet committed) */
    uint32_t committed;           /* last wptr handed to the hardware */
    uint32_t align;               /* commit alignment in dwords, power of two */
    void *ctx;
    int (*read_rptr)(void *ctx,uint32_t *rptr);
    int (*commit_wptr)(void *ctx,uint32_t wptr);
} amd_navi10_ring;
uint32_t amd_pm4_type3(unsigned opcode,unsigned total_dwords);
int amd_navi10_ring_init(amd_navi10_ring *,volatile uint32_t *mem,uint32_t dwords,uint32_t align,
    void *ctx,int (*read_rptr)(void *,uint32_t *),int (*commit_wptr)(void *,uint32_t));
/* Free dwords; 0 on rptr read failure or invalid rptr (fail closed). */
uint32_t amd_navi10_ring_space(const amd_navi10_ring *);
/* Queue complete packets. All-or-nothing: nothing is written if they do not fit. */
int amd_navi10_ring_emit(amd_navi10_ring *,const uint32_t *words,unsigned count);
/* WRITE_DATA of one dword to a GPU address with write-confirm (fence/seqno). */
int amd_navi10_ring_write_fence(amd_navi10_ring *,uint64_t gpu_address,uint32_t value);
/* INDIRECT_BUFFER: 4-byte aligned address, size in dwords, VMID 0..15. */
int amd_navi10_ring_indirect(amd_navi10_ring *,uint64_t gpu_address,uint32_t dwords,unsigned vmid);
/* Pad to alignment with NOP packets, then publish the new write pointer. */
int amd_navi10_ring_commit(amd_navi10_ring *);
#endif
