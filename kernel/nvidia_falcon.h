#ifndef DEVIL_NVIDIA_FALCON_H
#define DEVIL_NVIDIA_FALCON_H
#include <stddef.h>
#include <stdint.h>
#include "nvidia_fw_auth.h"
/* Falcon microcontroller loader/boot sequencer (SEC2 and similar engines).
 * Register offsets follow the open-source Nouveau falcon layout relative to the
 * engine's register page. Exercised against a mock register model only: NOT
 * verified on silicon, never bound automatically, and it does not complete the
 * GSP/booter handoff. A trusted owner must hold the engine exclusively. */
typedef struct {
    void *ctx;
    uint32_t (*read)(void *ctx,unsigned offset);
    void (*write)(void *ctx,unsigned offset,uint32_t value);
    int (*delay)(void *ctx,unsigned microseconds); /* returns 0 on failure */
} nvidia_falcon_io;
enum {
    NVIDIA_FALCON_MAILBOX0=0x040,NVIDIA_FALCON_MAILBOX1=0x044,
    NVIDIA_FALCON_CPUCTL=0x100,NVIDIA_FALCON_BOOTVEC=0x104,
    NVIDIA_FALCON_IMEMC=0x180,NVIDIA_FALCON_IMEMD=0x184,NVIDIA_FALCON_IMEMT=0x188,
    NVIDIA_FALCON_DMEMC=0x1c0,NVIDIA_FALCON_DMEMD=0x1c4,
    NVIDIA_FALCON_CPUCTL_START=0x2,NVIDIA_FALCON_CPUCTL_HALTED=0x10,
    NVIDIA_FALCON_IMEM_BLOCK=256,
    NVIDIA_FALCON_IMEM_MAX=1u<<17,NVIDIA_FALCON_DMEM_MAX=1u<<17
};
typedef struct {
    const uint8_t *code;size_t code_bytes;uint32_t code_offset,code_tag;
    const uint8_t *data;size_t data_bytes;uint32_t data_offset;
    uint32_t boot_vector;
    uint32_t mailbox0_arg,mailbox1_arg;
    unsigned timeout_us;
} nvidia_falcon_image;
/* Upload code/data and start the processor, then wait for halt and require
 * MAILBOX0 == 0 (success). Offsets and lengths must be 4-byte aligned and the
 * code offset 256-byte aligned. Returns 1 only on halted+success. */
int nvidia_falcon_boot(const nvidia_falcon_io *io,const nvidia_falcon_image *img);
/* Same, but refuses to touch hardware unless both images match their pins. */
int nvidia_falcon_boot_authenticated(const nvidia_falcon_io *io,const nvidia_falcon_image *img,
    const nvidia_fw_pin *code_pin,const nvidia_fw_pin *data_pin);
#endif
