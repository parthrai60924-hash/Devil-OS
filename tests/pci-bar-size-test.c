#include "pci_bar_size.h"
#include <assert.h>
int main(void){
    assert(pci_bar32_decode(0xf0000000,0xfff80000)==0x80000);
    assert(pci_bar32_decode(0xf0000008,0xfff80008)==0x80000);
    assert(!pci_bar32_decode(0xf0000000,0xfff90000));
    assert(!pci_bar32_decode(0xf0010000,0xfff80000));
    assert(!pci_bar32_decode(0xf0000000,0xfff80008));
    assert(!pci_bar32_decode(0,0xfff80000));
    assert(!pci_bar32_decode(0xf0000000,0xffffffff));
    assert(!pci_bar32_decode(0xf0000004,0xfff80004));
    return 0;
}
