#ifndef DEVIL_WIFI_AUTOLINK_H
#define DEVIL_WIFI_AUTOLINK_H
#include "ar9285_init.h"
/* Caller supplies the initialized radio and target beacon/credentials.
 * Poll from serialized task context, never from an interrupt handler. */
typedef struct {ar9285_transport *radio;wifi_mgr manager;unsigned attached,running;} wifi_autolink;
int wifi_autolink_start(wifi_autolink *,ar9285_transport *,const uint8_t mac[6],
    const uint8_t *,size_t,unsigned,const uint8_t *,size_t,uint64_t);
/* Select the target BSS channel automatically before association. Config
 * must provide trusted board policy and power targets for that channel.
 * Caller supplies a fresh beacon and serializes all operations. */
int wifi_autolink_connect(wifi_autolink *,const ar9285_init_config *,ar9285_init_result *,
    const uint8_t mac[6],const uint8_t *,size_t,unsigned,const uint8_t *,size_t,uint64_t);
void wifi_autolink_poll(wifi_autolink *,uint64_t);
int wifi_autolink_stop(wifi_autolink *);
/* Serialized single-radio discovery. Configuration and credentials are
 * caller-owned and must remain valid. Start with zero-initialized storage.
 * Scans only authorized transmit-capable channels. Recovery is disruptive,
 * not seamless roaming. Platform must provide beacon receive filtering. */
typedef const ar9285_init_config *(*wifi_channel_config)(void *,unsigned);
typedef struct {
    wifi_autolink link;
    wifi_transport scan;
    ar9285_init_result result;
    wifi_channel_config config;
    void *ctx;
    ar9285_transport *radio;
    const uint8_t *password;
    size_t password_len,ssid_len;
    uint8_t mac[6],ssid[32],frame[1600];
    unsigned h2e,channel,state;
    uint64_t deadline;
} wifi_discovery;
enum { WIFI_DISCOVERY_OFF,WIFI_DISCOVERY_NEXT,WIFI_DISCOVERY_LISTEN,
       WIFI_DISCOVERY_LINK,WIFI_DISCOVERY_WAIT,WIFI_DISCOVERY_FAULT };
int wifi_discovery_start(wifi_discovery *,wifi_channel_config,void *,
    const uint8_t mac[6],const uint8_t *,size_t,unsigned,const uint8_t *,size_t);
void wifi_discovery_poll(wifi_discovery *,uint64_t);
int wifi_discovery_stop(wifi_discovery *);
#endif
