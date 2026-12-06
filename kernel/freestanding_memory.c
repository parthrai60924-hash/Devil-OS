#include <stddef.h>
/* Clang may emit these calls for aggregate copies and initialization even
 * in freestanding mode. Volatile byte accesses prevent recursive lowering. */
void *memset(void *dest,int value,size_t n){
    volatile unsigned char *d=dest;
    while(n--)*d++=(unsigned char)value;
    return dest;
}
void *memcpy(void *restrict dest,const void *restrict src,size_t n){
    volatile unsigned char *d=dest;
    const volatile unsigned char *s=src;
    while(n--)*d++=*s++;
    return dest;
}
