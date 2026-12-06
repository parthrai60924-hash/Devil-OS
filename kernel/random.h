#ifndef DEVIL_RANDOM_H
#define DEVIL_RANDOM_H
#include <stddef.h>
#include <stdint.h>
/* CPU DRBG, available only when CPUID advertises RDRAND. No clock fallback. */
int random_bytes(void *,size_t);
int random_hardware_available(void);
/* Internal bounded fill primitive; source is called until success or limit. */
typedef int (*random_word_source)(void *,uint64_t *);
int random_fill_words(void *,size_t,random_word_source,void *);
#endif
