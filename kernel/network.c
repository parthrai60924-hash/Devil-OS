#include <stdint.h>

#include "network.h"
#include "e1000.h"
#include "rtl8139.h"
#include "virtio_net.h"
static int backend;
#include "pci.h"
#include "serial.h"

static char adapter_id[10];
static const pci_device_t *selected_adapter;
static const char *status = "NO ETHERNET ADAPTER";
static dhcp_lease_t lease;

static void write_hex16(char *out, uint16_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    for (unsigned i = 0; i < 4; i++)
        out[i] = digits[(value >> ((3 - i) * 4)) & 0xf];
}

void network_probe(void)
{
    selected_adapter = 0;
    for (unsigned i = 0; i < pci_device_count(); i++) {
        const pci_device_t *device = pci_device_get(i);
        if (device->class_code != 0x02 || device->subclass != 0)
            continue;
        if (!selected_adapter || (device->vendor_id == 0x10ec && device->device_id == 0x8139) || (device->vendor_id == 0x1af4 && device->device_id == 0x1000))
            selected_adapter = device;
        if (device->vendor_id == 0x8086 && device->device_id == 0x100e) {
            selected_adapter = device;
            break;
        }
    }
    if (selected_adapter) {
        write_hex16(adapter_id, selected_adapter->vendor_id);
        adapter_id[4] = ':';
        write_hex16(adapter_id + 5, selected_adapter->device_id);
        serial_print("NETWORK: PCI Ethernet adapter ");
        serial_print(adapter_id);
        serial_print(" detected.\r\n");
    }
}

void network_init(void)
{
    if (!selected_adapter)
        return;
    backend = 0;
    if (selected_adapter->vendor_id == 0x10ec && selected_adapter->device_id == 0x8139) {
        if (rtl8139_init(selected_adapter)) { backend = 2; status = "RTL8139 PACKET I/O READY"; }
        else status = "RTL8139 INITIALIZATION FAILED";
    } else if (selected_adapter->vendor_id == 0x8086 && selected_adapter->device_id == 0x100e) {
        if (e1000_init(selected_adapter)) { backend = 1; status = "E1000 PACKET I/O READY"; }
        else status = "E1000 INITIALIZATION FAILED";
    } else if (selected_adapter->vendor_id == 0x1af4 && selected_adapter->device_id == 0x1000) {
        if (virtio_net_init(selected_adapter)) { backend=3; status="VIRTIO NET PACKET I/O READY"; }
        else status="VIRTIO NET INITIALIZATION FAILED";
    } else status = "DRIVER UNAVAILABLE";

    serial_print("NETWORK: ");
    serial_print(status);
    serial_print("\r\n");
}

const char *network_adapter_id(void)
{
    return selected_adapter ? adapter_id : 0;
}

const char *network_status(void)
{
    return status;
}

int network_dhcp(void)
{
    dhcp_lease_t reply;
    if (!dhcp_acquire(&reply))
        return 0;
    lease = reply;
    char address[16];
    network_format_ipv4(lease.address, address);
    serial_print("NETWORK: DHCP ACK, assigned IPv4 address ");
    serial_print(address);
    serial_print("\r\n");
    return 1;
}

const dhcp_lease_t *network_lease(void)
{
    return lease.address ? &lease : 0;
}

void network_format_ipv4(uint32_t address, char out[16])
{
    char *p = out;
    for (int shift = 24; shift >= 0; shift -= 8) {
        unsigned octet = (address >> shift) & 255u;
        if (octet >= 100)
            *p++ = '0' + octet / 100;
        if (octet >= 10)
            *p++ = '0' + (octet / 10) % 10;
        *p++ = '0' + octet % 10;
        if (shift)
            *p++ = '.';
    }
    *p = 0;
}

const uint8_t *network_mac(void) { return backend==1?e1000_mac():backend==2?rtl8139_mac():backend==3?virtio_net_mac():0; }
int network_send(const uint8_t *p,unsigned n) { return backend==1?e1000_send(p,n):backend==2?rtl8139_send(p,n):backend==3?virtio_net_send(p,n):0; }
unsigned network_receive(uint8_t *p,unsigned n) { return backend==1?e1000_receive(p,n):backend==2?rtl8139_receive(p,n):backend==3?virtio_net_receive(p,n):0; }
