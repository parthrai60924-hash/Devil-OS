#ifndef DEVIL_WIFI_SA_QUERY_H
#define DEVIL_WIFI_SA_QUERY_H
#include "wifi_wpa3_link.h"
/* Caller-driven timeout policy; no autonomous scheduler or RF transport. */
typedef struct {uint8_t id[2];unsigned active,attempts;} wifi_sa_query;
size_t wifi_sa_query_request(wifi_wpa3_link *,wifi_sa_query *,uint8_t *,size_t);
/* 1 = matched authenticated response; 2 = request answered in out (44 bytes);
 * 0 = ignored. All input frames must originate from the associated AP. */
int wifi_sa_query_receive(wifi_wpa3_link *,wifi_sa_query *,const uint8_t *,size_t,uint8_t *,size_t);
#endif
