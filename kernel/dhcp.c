#include "dhcp.h"
#include "network.h"
#include "timer.h"

enum { ETHERNET = 14, IPV4 = 20, UDP = 8, BOOTP_FIXED = 240,
       DHCP_DISCOVER = 1, DHCP_OFFER = 2, DHCP_REQUEST = 3, DHCP_ACK = 5, DHCP_NAK = 6 };

static uint8_t tx_packet[640];
static uint8_t rx_packet[1518];
static uint32_t transaction = 0x4445564cu;

static uint16_t read16(const uint8_t *p)
{
    return (uint16_t)p[0] << 8 | p[1];
}

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void put16(uint8_t *p, uint16_t value)
{
    p[0] = value >> 8;
    p[1] = value;
}

static void put32(uint8_t *p, uint32_t value)
{
    put16(p, value >> 16);
    put16(p + 2, value);
}

static uint16_t ipv4_checksum(const uint8_t *p, unsigned length)
{
    uint32_t sum = 0;
    for (unsigned i = 0; i < length; i += 2)
        sum += read16(p + i);
    while (sum >> 16)
        sum = (sum & 0xffffu) + (sum >> 16);
    return (uint16_t)~sum;
}

static int send_message(const uint8_t *mac, uint8_t message, const dhcp_lease_t *offer)
{
    volatile uint8_t *clear = tx_packet;
    for (unsigned i = 0; i < sizeof(tx_packet); i++)
        clear[i] = 0;

    uint8_t *ip = tx_packet + ETHERNET;
    uint8_t *udp = ip + IPV4;
    uint8_t *bootp = udp + UDP;
    for (unsigned i = 0; i < 6; i++) {
        tx_packet[i] = 255;
        tx_packet[i + 6] = mac[i];
        bootp[i + 28] = mac[i];
    }
    put16(tx_packet + 12, 0x0800);
    bootp[0] = 1; bootp[1] = 1; bootp[2] = 6;
    put32(bootp + 4, transaction);
    put16(bootp + 10, 0x8000);
    put32(bootp + 236, 0x63825363);

    uint8_t *options = bootp + BOOTP_FIXED;
    *options++ = 53; *options++ = 1; *options++ = message;
    *options++ = 61; *options++ = 7; *options++ = 1;
    for (unsigned i = 0; i < 6; i++)
        *options++ = mac[i];
    if (offer) {
        *options++ = 50; *options++ = 4;
        put32(options, offer->address); options += 4;
        *options++ = 54; *options++ = 4;
        put32(options, offer->server); options += 4;
    }
    *options++ = 55; *options++ = 4;
    *options++ = 1; *options++ = 3; *options++ = 6; *options++ = 51;
    *options = 255;

    /* BOOTP requires a 300-byte message. Unused options are padded with zero. */
    const unsigned udp_length = UDP + 300;
    const unsigned ip_length = IPV4 + udp_length;
    ip[0] = 0x45;
    ip[8] = 64;
    ip[9] = 17;
    put16(ip + 2, ip_length);
    put32(ip + 16, UINT32_MAX);
    put16(ip + 10, ipv4_checksum(ip, IPV4));
    put16(udp, 68); put16(udp + 2, 67); put16(udp + 4, udp_length);
    return network_send(tx_packet, ETHERNET + ip_length);
}

static unsigned read_reply(const uint8_t *mac, unsigned length, dhcp_lease_t *reply)
{
    if (length < ETHERNET + IPV4 + UDP + BOOTP_FIXED || read16(rx_packet + 12) != 0x0800)
        return 0;

    const uint8_t *ip = rx_packet + ETHERNET;
    unsigned header = (ip[0] & 15) * 4;
    unsigned ip_length = read16(ip + 2);
    if ((ip[0] >> 4) != 4 || header < IPV4 || ip[9] != 17 ||
        (read16(ip + 6) & 0x3fffu) || ip_length > length - ETHERNET ||
        ip_length < header + UDP + BOOTP_FIXED || ipv4_checksum(ip, header))
        return 0;

    const uint8_t *udp = ip + header;
    unsigned udp_length = read16(udp + 4);
    if (read16(udp) != 67 || read16(udp + 2) != 68 ||
        udp_length < UDP + BOOTP_FIXED || udp_length > ip_length - header)
        return 0;

    const uint8_t *bootp = udp + UDP;
    if (bootp[0] != 2 || bootp[1] != 1 || bootp[2] != 6 ||
        read32(bootp + 4) != transaction || read32(bootp + 236) != 0x63825363)
        return 0;
    for (unsigned i = 0; i < 6; i++)
        if (bootp[28 + i] != mac[i])
            return 0;

    reply->address = read32(bootp + 16);
    reply->netmask = reply->gateway = reply->dns = reply->server = reply->lease_seconds = 0;
    const uint8_t *options = bootp + BOOTP_FIXED;
    const uint8_t *end = udp + udp_length;
    unsigned message = 0;

    while (options < end) {
        unsigned code = *options++;
        if (code == 0)
            continue;
        if (code == 255)
            return message;
        if (options == end)
            return 0;
        unsigned size = *options++;
        if ((unsigned)(end - options) < size)
            return 0;
        if (code == 53 && size == 1)
            message = options[0];
        else if (code == 1 && size == 4)
            reply->netmask = read32(options);
        else if (code == 3 && size >= 4)
            reply->gateway = read32(options);
        else if (code == 6 && size >= 4)
            reply->dns = read32(options);
        else if (code == 54 && size == 4)
            reply->server = read32(options);
        else if (code == 51 && size == 4)
            reply->lease_seconds = read32(options);
        options += size;
    }
    return 0;
}

static int wait_reply(const uint8_t *mac, unsigned expected,
                      const dhcp_lease_t *offer, dhcp_lease_t *reply)
{
    uint64_t start = timer_get_ticks();
    for (unsigned poll = 0; poll < 20000000; poll++) {
        unsigned length = network_receive(rx_packet, sizeof(rx_packet));
        if (length) {
            unsigned type = read_reply(mac, length, reply);
            if (expected == DHCP_ACK && type == DHCP_NAK && reply->server == offer->server)
                return 0;
            if (type == expected && reply->address && reply->server &&
                (!offer || (reply->address == offer->address && reply->server == offer->server)))
                return 1;
        }
        if (timer_get_ticks() - start >= 250)
            break;
        __asm__ volatile ("pause");
    }
    return 0;
}

int dhcp_acquire(dhcp_lease_t *lease)
{
    const uint8_t *mac = network_mac();
    if (!mac || !lease)
        return 0;

    transaction++;
    dhcp_lease_t offer;
    if (!send_message(mac, DHCP_DISCOVER, 0) ||
        !wait_reply(mac, DHCP_OFFER, 0, &offer))
        return 0;
    return send_message(mac, DHCP_REQUEST, &offer) &&
           wait_reply(mac, DHCP_ACK, &offer, lease);
}
