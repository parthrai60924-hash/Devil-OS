#ifndef DEVIL_WIFI_AUTOLINK_H
#define DEVIL_WIFI_AUTOLINK_H
#include "ar9285_transport.h"
/* Caller supplies the initialized radio and target beacon/credentials.
 * Poll from serialized task context, never from an interrupt handler. */
typedef struct {ar9285_transport *radio;wifi_mgr manager;unsigned attached,running;} wifi_autolink;
int wifi_autolink_start(wifi_autolink *,ar9285_transport *,const uint8_t mac[6],
    const uint8_t *,size_t,unsigned,const uint8_t *,size_t,uint64_t);
void wifi_autolink_poll(wifi_autolink *,uint64_t);
int wifi_autolink_stop(wifi_autolink *);
#endif
