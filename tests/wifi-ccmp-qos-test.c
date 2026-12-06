#include <assert.h>
#include <string.h>
#include "wifi_link.h"
/* Vectors generated independently with Python cryptography AESCCM (RFC 3610,
 * M=8, L=2) from the 802.11 QoS CCMP AAD/nonce layout, not from kernel code.
 * Key = 00..0f, STA 02:00:00:00:00:01, BSSID 02:00:00:00:00:02. */
static const uint8_t qos_tid5_pn1234[]={0x88,0x42,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x01,0x02,0x00,0x00,0x00,0x00,0x02,0x02,0x00,0x00,0x00,0x00,0x09,0x70,0x00,0x05,0x00,0x34,0x12,0x00,0x20,0x00,0x00,0x00,0x00,0xb9,0x74,0xeb,0x28,0x48,0xbc,0x50,0x63,0xd6,0xfb,0x93,0x83,0x08,0x68,0x54,0x7b,0x13,0xa6,0x72,0xd7,0x70,0xde,0xed,0x0f,0xbb,0x4d,0xd9,0x60,0x35,0xdd};
static const uint8_t qos_tid6_pn3[]={0x88,0x42,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x01,0x02,0x00,0x00,0x00,0x00,0x02,0x02,0x00,0x00,0x00,0x00,0x09,0x80,0x00,0x06,0x00,0x03,0x00,0x00,0x20,0x00,0x00,0x00,0x00,0x6e,0x81,0x08,0xd6,0xa4,0xbc,0xb5,0x81,0xbd,0x77,0x94,0xf6,0x00,0xc3,0x60,0xb4,0x56,0x2d,0xd1,0xa2,0xf9,0x93,0xcd,0xec,0x89};
static const uint8_t qos_tid5_pn1234_again[]={0x88,0x42,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x01,0x02,0x00,0x00,0x00,0x00,0x02,0x02,0x00,0x00,0x00,0x00,0x09,0x90,0x00,0x05,0x00,0x34,0x12,0x00,0x20,0x00,0x00,0x00,0x00,0xb9,0x74,0xeb,0x28,0x48,0xbc,0x50,0x63,0xd6,0xfb,0x93,0x83,0x08,0x68,0x54,0x7b,0x13,0xa6,0x72,0xd7,0x70,0xde,0xed,0x0f,0xbb,0x4d,0xd9,0x60,0x35,0xdd};
static const uint8_t qos_bcast_tid0_pn40[]={0x88,0x42,0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0x02,0x00,0x00,0x00,0x00,0x02,0x02,0x00,0x00,0x00,0x00,0x09,0xa0,0x00,0x00,0x00,0x28,0x00,0x00,0x60,0x00,0x00,0x00,0x00,0x70,0xfa,0xe9,0x57,0x9b,0x2b,0xc6,0x16,0x5a,0x74,0x6d,0x78,0x4c,0x52,0x38,0x59,0xc5,0xd5,0x40,0x55,0x9c,0x22,0xfc,0x72,0xbe};
int main(void){
    wifi_ccmp c={0};uint8_t key[16],plain[128];for(unsigned i=0;i<16;i++)key[i]=i;
    assert(wifi_ccmp_install(&c,key,0,0));
    /* Direct CCMP: TID 5 accepted, tamper and replay rejected, other TID independent. */
    size_t n=sizeof qos_tid5_pn1234;
    uint8_t bad[sizeof qos_tid5_pn1234];memcpy(bad,qos_tid5_pn1234,n);bad[n-1]^=1;
    assert(!wifi_ccmp_open_qos(&c,bad,n,plain,sizeof plain));
    memcpy(bad,qos_tid5_pn1234,n);bad[24]=6;assert(!wifi_ccmp_open_qos(&c,bad,n,plain,sizeof plain)); /* TID is authenticated */
    memcpy(bad,qos_tid5_pn1234,n);bad[0]=8;assert(!wifi_ccmp_open_qos(&c,bad,n,plain,sizeof plain));
    memcpy(bad,qos_tid5_pn1234,n);bad[24]|=0x80;assert(!wifi_ccmp_open_qos(&c,bad,n,plain,sizeof plain)); /* A-MSDU rejected */
    memcpy(bad,qos_tid5_pn1234,n);bad[22]|=1;assert(!wifi_ccmp_open_qos(&c,bad,n,plain,sizeof plain));    /* fragment rejected */
    assert(wifi_ccmp_open_qos(&c,qos_tid5_pn1234,n,plain,sizeof plain)==n-16);
    assert(plain[1]==2&&!memcmp(plain+34,"hello qos ccmp",14));
    assert(!wifi_ccmp_open_qos(&c,qos_tid5_pn1234_again,sizeof qos_tid5_pn1234_again,plain,sizeof plain));
    assert(wifi_ccmp_open_qos(&c,qos_tid6_pn3,sizeof qos_tid6_pn3,plain,sizeof plain)); /* lower PN, different TID */
    assert(c.rx_pn_tid[5]==0x1234&&c.rx_pn_tid[6]==3);
    /* Full link path: QoS data converts to the same Ethernet frame as non-QoS. */
    wifi_link l={0};wifi_wpa2 w={0};
    const uint8_t sta[]={2,0,0,0,0,1},bssid[]={2,0,0,0,0,2};
    memcpy(l.station.mac,sta,6);memcpy(l.station.ap,bssid,6);l.station.state=WIFI_KEY_WAIT;
    memcpy(w.sta,sta,6);memcpy(w.ap,bssid,6);w.state=3;w.gtk_index=1;
    for(unsigned i=0;i<16;i++){w.ptk[32+i]=i;w.gtk[i]=i;}
    assert(wifi_link_activate(&l,&w,0,1));
    uint8_t eth[128];
    size_t e=wifi_link_rx(&l,qos_tid5_pn1234,n,eth,sizeof eth);
    assert(e==14+14&&!memcmp(eth,sta,6)&&eth[6]==2&&eth[11]==9&&eth[12]==8&&eth[13]==0&&!memcmp(eth+14,"hello qos ccmp",14));
    assert(!wifi_link_rx(&l,qos_tid5_pn1234,n,eth,sizeof eth)); /* replay through the link */
    /* Group-addressed QoS uses the group key (index 1 here, key id bits set). */
    e=wifi_link_rx(&l,qos_bcast_tid0_pn40,sizeof qos_bcast_tid0_pn40,eth,sizeof eth);
    assert(e==14+9&&eth[0]==255&&!memcmp(eth+14,"broadcast",9));
    /* Reproduce independent receive vector exactly using TX. */
    wifi_ccmp tx={0};uint8_t sealed[128],decoded[128];
    assert(wifi_ccmp_install(&tx,key,0,0));tx.tx_pn=0x1233;
    wifi_ccmp fresh={0};assert(wifi_ccmp_install(&fresh,key,0,0));
    assert(wifi_ccmp_open_qos(&fresh,qos_tid5_pn1234,n,decoded,sizeof decoded)==n-16);
    assert(wifi_ccmp_seal_qos(&tx,decoded,n-16,sealed,sizeof sealed)==n);
    assert(!memcmp(sealed,qos_tid5_pn1234,n));
    assert(!wifi_ccmp_seal_qos(&tx,decoded,n-16,sealed,n-1));
    decoded[24]|=0x80;assert(!wifi_ccmp_seal_qos(&tx,decoded,n-16,sealed,sizeof sealed));decoded[24]&=0x7f;
    decoded[22]|=1;assert(!wifi_ccmp_seal_qos(&tx,decoded,n-16,sealed,sizeof sealed));decoded[22]&=0xf0;
    assert(tx.tx_pn==0x1234);
    /* Ethernet-to-QoS transmit path, then decrypt with a peer key. */
    memcpy(eth+6,sta,6);memcpy(eth,bssid,6);eth[12]=8;eth[13]=0;
    assert(!wifi_link_tx_qos(&l,eth,e,8,sealed,sizeof sealed));
    size_t q=wifi_link_tx_qos(&l,eth,e,5,sealed,sizeof sealed);
    assert(q==e+36&&sealed[0]==0x88&&sealed[24]==5);
    wifi_ccmp peer={0};assert(wifi_ccmp_install(&peer,key,0,0));
    assert(wifi_ccmp_open_qos(&peer,sealed,q,decoded,sizeof decoded)==q-16);
    assert(!memcmp(decoded+4,bssid,6)&&!memcmp(decoded+10,sta,6));
    assert(!memcmp(decoded+32,eth+12,e-12));
    wifi_link_clear(&l);return 0;
}
