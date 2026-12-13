#ifndef DEVIL_SPIRV_H
#define DEVIL_SPIRV_H
#include <stdint.h>
#include <stddef.h>
/* Validated SPIR-V 1.0 fragment profile. Immutable module during import.
 * A lane is a float32 literal or a selector into interpolated RGBA. */
typedef struct { uint32_t bits[4]; unsigned char source[4]; } devil_spv_fragment;
int devil_spv_import(const uint32_t *,size_t,devil_spv_fragment *);
uint32_t devil_spv_shade(void *,uint32_t,uint32_t);
/* GFX1010 constant pixel shader. Returns dwords, zero on failure.
 * Owner supplies SPI_SHADER_COL_FORMAT=32_ABGR, MRT0 and four VGPRs.
 * Output is code only, not a complete pipeline or executable mapping. */
unsigned devil_spv_gfx1010(const devil_spv_fragment *,uint32_t *,unsigned);
#endif
