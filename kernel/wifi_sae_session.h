#ifndef DEVIL_WIFI_SAE_SESSION_H
#define DEVIL_WIFI_SAE_SESSION_H
#include <stddef.h>
#include <stdint.h>
/* Initial group-19 SAE payload exchange, excluding tokens, H2E negotiation
 * and retransmission. A reviewed constant-time crypto provider is required.
 * An experimental native legacy provider exists; no live SAE is enabled. */
typedef struct {
    int (*prepare)(void *,const uint8_t *,size_t,const uint8_t [6],const uint8_t [6],uint8_t [96]);
    int (*derive)(void *,const uint8_t [96],uint8_t [32],uint8_t [32]);
    void (*clear)(void *);
} wifi_sae_backend;
typedef struct {
    const wifi_sae_backend *backend;void *ctx;
    uint8_t own_mac[6],peer_mac[6],own[96],peer[96],kck[32],pmk[32],pmkid[16];
    unsigned state;
} wifi_sae_session;
/* Initialize session to zero before use; begin takes exclusive backend context. */
int wifi_sae_start(wifi_sae_session *,const wifi_sae_backend *,void *,const uint8_t *,size_t,const uint8_t *,const uint8_t *);
size_t wifi_sae_commit(const wifi_sae_session *,uint8_t *,size_t);
int wifi_sae_receive_commit(wifi_sae_session *,const uint8_t *,size_t);
size_t wifi_sae_confirm(wifi_sae_session *,uint8_t *,size_t);
int wifi_sae_receive_confirm(wifi_sae_session *,const uint8_t *,size_t);
int wifi_sae_export(wifi_sae_session *,uint8_t [32],uint8_t [16]);
void wifi_sae_abort(wifi_sae_session *);
#endif
