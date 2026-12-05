#include "dv_elf.h"

#define PAGE      4096ULL
#define EHDR_SIZE 64u
#define PHDR_SIZE 56u
#define MAX_PHNUM 64u
#define PT_LOAD    1u
#define PT_DYNAMIC 2u
#define PT_INTERP  3u

static uint16_t rd16(const uint8_t *p) { return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32); }
static int add_ovf(uint64_t a, uint64_t b, uint64_t *r) { return __builtin_add_overflow(a, b, r); }

const char *dvelf_strerror(dvelf_status s)
{
    switch (s) {
    case DVELF_OK: return "ok";
    case DVELF_E_NULL: return "null argument";
    case DVELF_E_LIMITS: return "invalid address limits";
    case DVELF_E_TOO_SMALL: return "file too small for ELF header";
    case DVELF_E_MAGIC: return "not an ELF file";
    case DVELF_E_CLASS: return "not 64-bit ELF";
    case DVELF_E_ENDIAN: return "not little-endian";
    case DVELF_E_VERSION: return "unsupported ELF version";
    case DVELF_E_MACHINE: return "not x86-64";
    case DVELF_E_TYPE: return "not a static executable (ET_EXEC)";
    case DVELF_E_DYNAMIC: return "dynamic linking not supported";
    case DVELF_E_PHENT: return "bad header sizes";
    case DVELF_E_PHRANGE: return "program headers outside file";
    case DVELF_E_NO_LOAD: return "no loadable segments";
    case DVELF_E_TOO_MANY: return "too many loadable segments";
    case DVELF_E_SEG_FILE: return "segment data outside file";
    case DVELF_E_SEG_SIZE: return "segment filesz > memsz";
    case DVELF_E_SEG_RANGE: return "segment outside user address range";
    case DVELF_E_SEG_ALIGN: return "bad segment alignment";
    case DVELF_E_SEG_FLAGS: return "bad segment flags";
    case DVELF_E_SEG_WX: return "writable+executable segment refused";
    case DVELF_E_OVERLAP: return "segments share pages";
    case DVELF_E_TOO_BIG: return "image too large";
    case DVELF_E_ENTRY: return "entry point not in executable segment";
    case DVELF_E_BUFFER: return "destination buffer too small";
    }
    return "unknown error";
}

dvelf_status dvelf_parse(const void *image, size_t size,
                         const dvelf_limits *lim, dvelf_info *out)
{
    const uint8_t *b = (const uint8_t *)image;
    uint8_t *o;
    size_t i, j;
    uint64_t phoff, phend, entry, lo = 0, hi = 0, tmp;
    uint16_t phnum;
    int entry_ok = 0;

    if (!out) return DVELF_E_NULL;
    o = (uint8_t *)out;
    for (i = 0; i < sizeof *out; i++) o[i] = 0;
    if (!image || !lim) return DVELF_E_NULL;
    if (lim->user_lo >= lim->user_hi) return DVELF_E_LIMITS;
    if (size < EHDR_SIZE) return DVELF_E_TOO_SMALL;

    if (b[0] != 0x7f || b[1] != 'E' || b[2] != 'L' || b[3] != 'F') return DVELF_E_MAGIC;
    if (b[4] != 2) return DVELF_E_CLASS;
    if (b[5] != 1) return DVELF_E_ENDIAN;
    if (b[6] != 1) return DVELF_E_VERSION;
    if (rd16(b + 16) != 2) return DVELF_E_TYPE;
    if (rd16(b + 18) != 62) return DVELF_E_MACHINE;
    if (rd32(b + 20) != 1) return DVELF_E_VERSION;

    entry = rd64(b + 24);
    phoff = rd64(b + 32);
    if (rd16(b + 52) != EHDR_SIZE || rd16(b + 54) != PHDR_SIZE) return DVELF_E_PHENT;
    phnum = rd16(b + 56);
    if (phnum == 0 || phnum > MAX_PHNUM) return DVELF_E_PHRANGE;
    if (phoff < EHDR_SIZE) return DVELF_E_PHRANGE;
    if (add_ovf(phoff, (uint64_t)phnum * PHDR_SIZE, &phend) || phend > size) return DVELF_E_PHRANGE;

    for (i = 0; i < phnum; i++) {
        const uint8_t *p = b + (size_t)phoff + i * PHDR_SIZE;
        uint32_t type = rd32(p), flags = rd32(p + 4);
        uint64_t offset = rd64(p + 8), vaddr = rd64(p + 16);
        uint64_t filesz = rd64(p + 32), memsz = rd64(p + 40), align = rd64(p + 48);
        uint64_t end;
        dvelf_segment *s;

        if (type == PT_DYNAMIC || type == PT_INTERP) return DVELF_E_DYNAMIC;
        if (type != PT_LOAD || memsz == 0) continue;
        if (out->nseg >= DVELF_MAX_SEGMENTS) return DVELF_E_TOO_MANY;
        if (filesz > memsz) return DVELF_E_SEG_SIZE;
        if (add_ovf(offset, filesz, &tmp) || tmp > size) return DVELF_E_SEG_FILE;
        if (add_ovf(vaddr, memsz, &end)) return DVELF_E_SEG_RANGE;
        if (vaddr < lim->user_lo || end > lim->user_hi) return DVELF_E_SEG_RANGE;
        if (end > UINT64_MAX - (PAGE - 1)) return DVELF_E_SEG_RANGE;
        if ((flags & ~7u) != 0 || (flags & 7u) == 0) return DVELF_E_SEG_FLAGS;
        if ((flags & DVELF_PF_W) && (flags & DVELF_PF_X) && !lim->allow_wx) return DVELF_E_SEG_WX;
        if (align > 1) {
            if (align & (align - 1)) return DVELF_E_SEG_ALIGN;
            if ((vaddr % align) != (offset % align)) return DVELF_E_SEG_ALIGN;
        }
        s = &out->seg[out->nseg];
        s->offset = offset; s->vaddr = vaddr; s->filesz = filesz; s->memsz = memsz; s->flags = flags;
        if (out->nseg == 0 || vaddr < lo) lo = vaddr;
        if (out->nseg == 0 || end > hi) hi = end;
        out->nseg++;
    }
    if (out->nseg == 0) return DVELF_E_NO_LOAD;

    out->region_lo = lo & ~(PAGE - 1);
    out->region_size = ((hi + PAGE - 1) & ~(PAGE - 1)) - out->region_lo;
    if (lim->max_region && out->region_size > lim->max_region) return DVELF_E_TOO_BIG;

    for (i = 0; i < out->nseg; i++) {
        uint64_t alo = out->seg[i].vaddr & ~(PAGE - 1);
        uint64_t ahi = (out->seg[i].vaddr + out->seg[i].memsz + PAGE - 1) & ~(PAGE - 1);
        for (j = i + 1; j < out->nseg; j++) {
            uint64_t blo = out->seg[j].vaddr & ~(PAGE - 1);
            uint64_t bhi = (out->seg[j].vaddr + out->seg[j].memsz + PAGE - 1) & ~(PAGE - 1);
            if (alo < bhi && blo < ahi) return DVELF_E_OVERLAP;
        }
        if ((out->seg[i].flags & DVELF_PF_X) && entry >= out->seg[i].vaddr &&
            entry - out->seg[i].vaddr < out->seg[i].filesz)
            entry_ok = 1;
    }
    if (!entry_ok) return DVELF_E_ENTRY;
    out->entry = entry;
    return DVELF_OK;
}

dvelf_status dvelf_load_image(const dvelf_info *info, const void *image,
                              size_t size, void *dest, uint64_t dest_len)
{
    const uint8_t *src = (const uint8_t *)image;
    uint8_t *d = (uint8_t *)dest;
    uint64_t i, k, tmp;

    if (!info || !image || !dest) return DVELF_E_NULL;
    if (info->nseg == 0 || info->nseg > DVELF_MAX_SEGMENTS) return DVELF_E_NO_LOAD;
    if (dest_len < info->region_size) return DVELF_E_BUFFER;
    for (i = 0; i < info->region_size; i++) d[i] = 0;
    for (i = 0; i < info->nseg; i++) {
        const dvelf_segment *s = &info->seg[i];
        uint64_t rel;
        if (add_ovf(s->offset, s->filesz, &tmp) || tmp > size) return DVELF_E_SEG_FILE;
        if (s->vaddr < info->region_lo) return DVELF_E_SEG_RANGE;
        rel = s->vaddr - info->region_lo;
        if (add_ovf(rel, s->memsz, &tmp) || tmp > info->region_size) return DVELF_E_SEG_RANGE;
        for (k = 0; k < s->filesz; k++) d[rel + k] = src[s->offset + k];
    }
    return DVELF_OK;
}
