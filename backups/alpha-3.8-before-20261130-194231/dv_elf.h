/*
 * dv_elf: ELF64 executable validation and image loading for DEVIL OS.
 *
 * Accepts only: little-endian ELF64, ET_EXEC, EM_X86_64, static (no PT_INTERP
 * or PT_DYNAMIC). All offsets and sizes are checked with overflow-safe
 * arithmetic before anything is copied.
 *
 * Usage: dvelf_parse() validates the file and fills dvelf_info. The caller
 * allocates info.region_size bytes (page-aligned) and calls dvelf_load_image(),
 * which zeroes the region and copies each PT_LOAD segment to
 * (dest + vaddr - region_lo). The caller then maps that memory at region_lo
 * in the target address space. This module does not map memory, switch
 * privilege or run code.
 */
#ifndef DV_ELF_H
#define DV_ELF_H
#include <stdint.h>
#include <stddef.h>

#define DVELF_MAX_SEGMENTS 8

typedef enum {
    DVELF_OK = 0, DVELF_E_NULL, DVELF_E_LIMITS, DVELF_E_TOO_SMALL, DVELF_E_MAGIC,
    DVELF_E_CLASS, DVELF_E_ENDIAN, DVELF_E_VERSION, DVELF_E_MACHINE, DVELF_E_TYPE,
    DVELF_E_DYNAMIC, DVELF_E_PHENT, DVELF_E_PHRANGE, DVELF_E_NO_LOAD,
    DVELF_E_TOO_MANY, DVELF_E_SEG_FILE, DVELF_E_SEG_SIZE, DVELF_E_SEG_RANGE,
    DVELF_E_SEG_ALIGN, DVELF_E_SEG_FLAGS, DVELF_E_SEG_WX, DVELF_E_OVERLAP,
    DVELF_E_TOO_BIG, DVELF_E_ENTRY, DVELF_E_BUFFER
} dvelf_status;

#define DVELF_PF_X 1u
#define DVELF_PF_W 2u
#define DVELF_PF_R 4u

typedef struct {
    uint64_t offset, vaddr, filesz, memsz;
    uint32_t flags;
} dvelf_segment;

typedef struct {
    uint64_t entry;
    uint64_t region_lo;     /* page-aligned lowest address */
    uint64_t region_size;   /* page-aligned size of lo..hi */
    uint32_t nseg;
    dvelf_segment seg[DVELF_MAX_SEGMENTS];
} dvelf_info;

typedef struct {
    uint64_t user_lo;       /* lowest address an app may use  */
    uint64_t user_hi;       /* one past highest address       */
    uint64_t max_region;    /* max bytes of lo..hi (0 = none) */
    uint32_t allow_wx;      /* nonzero allows W+X segments    */
} dvelf_limits;

const char *dvelf_strerror(dvelf_status s);
dvelf_status dvelf_parse(const void *image, size_t size,
                         const dvelf_limits *lim, dvelf_info *out);
dvelf_status dvelf_load_image(const dvelf_info *info, const void *image,
                              size_t size, void *dest, uint64_t dest_len);
#endif
