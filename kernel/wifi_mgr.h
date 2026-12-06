#ifndef DEVIL_WIFI_MGR_H
#define DEVIL_WIFI_MGR_H
#include "wifi_wpa3_station.h"
#include "wifi_wpa3_rekey.h"
#include "wifi_wpa3_pairwise.h"
#include "wifi_sa_query.h"
#include "wifi_amsdu_crypto.h"

/* Timer-driven WPA3 connection manager for one BSS.
 *
 * Sits between a radio transport and the protocol components: it owns the
 * retransmission timers (SAE, association), the M4 transmit confirmation, SA
 * Query scheduling, group/pairwise rekey dispatch and the data path.
 *
 * The caller supplies a transport (frames are bare 802.11, no FCS) and a
 * monotonic millisecond clock by calling wifi_mgr_poll() regularly. Nothing
 * here touches hardware: no real radio driver exists yet, so this has only
 * been exercised against a simulated access point. */
typedef struct {
    void *ctx;
    int (*tx)(void *ctx,const uint8_t *frame,size_t n);   /* 1 = accepted by the radio */
    size_t (*rx)(void *ctx,uint8_t *buf,size_t cap);      /* 0 = nothing pending */
    int (*channel)(void *ctx,unsigned channel);           /* optional; 1 = tuned */
    int (*poll)(void *ctx,uint64_t now_ms); /* optional serialized maintenance */
} wifi_transport;

typedef enum {WIFI_MGR_IDLE,WIFI_MGR_AUTH,WIFI_MGR_ASSOC,WIFI_MGR_KEYS,WIFI_MGR_CONNECTED,WIFI_MGR_FAILED} wifi_mgr_state_t;
typedef enum {
    WIFI_MGR_NO_ERROR,WIFI_MGR_ERR_BAD_ARGS,WIFI_MGR_ERR_CHANNEL,WIFI_MGR_ERR_START,
    WIFI_MGR_ERR_TIMEOUT,WIFI_MGR_ERR_REJECTED,WIFI_MGR_ERR_DEAUTH,WIFI_MGR_ERR_SA_QUERY,
    WIFI_MGR_ERR_REKEY,WIFI_MGR_ERR_TX,WIFI_MGR_ERR_TRANSPORT
} wifi_mgr_reason_t;

#define WIFI_MGR_AUTH_TIMEOUT_MS 300u
#define WIFI_MGR_ASSOC_TIMEOUT_MS 300u
#define WIFI_MGR_KEYS_TIMEOUT_MS 3000u
#define WIFI_MGR_M4_RETRY_MS 50u
#define WIFI_MGR_MAX_TRIES 4u
#define WIFI_MGR_SA_RETRY_MS 201u
#define WIFI_MGR_SA_MAX_MS 1000u
#define WIFI_MGR_REKEY_TIMEOUT_MS 2000u

typedef struct {
    wifi_transport t;
    wifi_wpa3_station sta;
    wifi_sa_query sa;
    unsigned state,reason,tries,m4_pending;
    uint64_t deadline,sa_start,sa_next,rekey_deadline;
    size_t last_len,rxq_len;
    uint8_t last[800],raw[3881],out[3881],eth[1600],body[1700],rxq[1536];
    uint8_t aggregate[3839];
    size_t aggregate_len;
    unsigned aggregate_count,aggregate_next;
} wifi_mgr;

/* Begin connecting. beacon is a captured beacon or probe response of the
 * target BSS (bare frame). Returns 0 and leaves the manager FAILED on error. */
int wifi_mgr_start(wifi_mgr *,const wifi_transport *,const uint8_t mac[6],const uint8_t *beacon,size_t,unsigned h2e,const uint8_t *password,size_t,uint64_t now_ms);
/* Drain received frames and run timers. Call often (at least every ~50 ms). */
void wifi_mgr_poll(wifi_mgr *,uint64_t now_ms);
/* Ethernet frame out (CONNECTED only). Returns 1 if handed to the transport. */
int wifi_mgr_send(wifi_mgr *,const uint8_t *eth,size_t);
/* Next received Ethernet frame (excluding EAPOL); returns its length or 0. */
size_t wifi_mgr_recv(wifi_mgr *,uint8_t *eth,size_t cap);
unsigned wifi_mgr_state(const wifi_mgr *);
unsigned wifi_mgr_reason(const wifi_mgr *);
void wifi_mgr_stop(wifi_mgr *);
/* Explicit QoS data TX, after peer QoS capability is established by caller. */
int wifi_mgr_send_qos(wifi_mgr *,const uint8_t *,size_t,unsigned tid);
/* Batch TX: returns number of frames accepted; non-SPP peers use individual frames. */
unsigned wifi_mgr_send_batch(wifi_mgr *,const wifi_amsdu_frame *,unsigned count,unsigned tid);
#endif
