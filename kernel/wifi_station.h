#ifndef DEVIL_WIFI_STATION_H
#define DEVIL_WIFI_STATION_H
#include "wifi_scan.h"
typedef enum { WIFI_IDLE,WIFI_AUTH_WAIT,WIFI_ASSOC_WAIT,WIFI_ASSOCIATED_OPEN,WIFI_KEY_WAIT,WIFI_FAILED } wifi_state;
typedef struct {uint8_t mac[6],ap[6];char ssid[33];unsigned ssid_len,channel,seq,aid,secure;wifi_state state;} wifi_station;
int wifi_station_start(wifi_station *,const uint8_t mac[6],const wifi_bss *,int secure);
size_t wifi_station_request(wifi_station *,uint8_t *,size_t);
int wifi_station_response(wifi_station *,const uint8_t *,size_t);
size_t wifi_station_tx(wifi_station *,const uint8_t *,size_t,uint8_t *,size_t);
size_t wifi_station_rx(const wifi_station *,const uint8_t *,size_t,uint8_t *,size_t);
#endif
