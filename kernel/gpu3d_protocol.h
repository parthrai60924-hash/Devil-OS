#ifndef DEVIL_GPU3D_PROTOCOL_H
#define DEVIL_GPU3D_PROTOCOL_H
#include <stdint.h>
enum { GPU3D_MAX_WORDS = 1000, GPU3D_OK_NODATA=0x1100 };
typedef int (*gpu3d_exchange)(const uint32_t *request, unsigned bytes);
void gpu3d_protocol_bind(gpu3d_exchange exchange);
#endif
