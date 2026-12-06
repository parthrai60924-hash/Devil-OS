#ifndef DEVIL_WIFI_WPA3_H
#define DEVIL_WIFI_WPA3_H
#include "wifi_sae_session.h"
#include "wifi_pmf.h"
/* Initial SAE/CCMP/BIP-CMAC-128 key exchange, strict single-suite RSN.
 * Narrow retransmission support. No radio or user credential input. */
typedef struct {
    uint8_t pmk[32],pmkid[16],ap[6],sta[6],anonce[32],snonce[32],ptk[48],gtk[16],igtk[16],last_m3[16];
    uint64_t replay,ipn,group_rsc;
    unsigned state,gtk_id,igtk_id,pmk_valid;
    unsigned ap_spp,local_spp; /* RSN capability bits 10 and 11 */
} wifi_wpa3;
int wifi_wpa3_begin(wifi_wpa3 *,wifi_sae_session *);
int wifi_wpa3_begin_nonce(wifi_wpa3 *,wifi_sae_session *,const uint8_t [32]);
size_t wifi_wpa3_step(wifi_wpa3 *,const uint8_t *,size_t,uint8_t *,size_t);
int wifi_wpa3_install_bip(wifi_wpa3 *,wifi_bip *,int m4_sent);
void wifi_wpa3_clear(wifi_wpa3 *);
#endif
