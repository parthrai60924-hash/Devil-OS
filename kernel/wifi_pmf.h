#ifndef DEVIL_WIFI_PMF_H
#define DEVIL_WIFI_PMF_H
#include <stdint.h>
#include <stddef.h>
/* BIP-CMAC-128 receive verification for group robust management frames.
 * Separate per-key replay state. Does not install IGTK from EAPOL or
 * implement unicast protected management frames or SA Query. */
typedef struct {uint8_t key[16];uint64_t ipn;unsigned keyid,valid;} wifi_bip;
int wifi_bip_install(wifi_bip *,const uint8_t *,unsigned,uint64_t);
int wifi_bip_verify(wifi_bip *,const uint8_t *,size_t,const uint8_t ap[6]);
void wifi_bip_clear(wifi_bip *);
#endif
