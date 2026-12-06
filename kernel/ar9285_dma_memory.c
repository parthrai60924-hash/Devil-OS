#include "ar9285_transport.h"
#include "memory.h"

static void clear_page(uint64_t hhdm,uint64_t physical)
{
    volatile uint8_t *p=(volatile uint8_t *)(uintptr_t)(hhdm+physical);
    for(unsigned i=0;i<4096;i++)p[i]=0;
}

int ar9285_dma_memory_allocate(ar9285_dma_memory *m,ar9285_transport *t,unsigned capacity)
{
    if(!m||!t||!t->engine||m->transport||t->active||
       t->engine->state!=AR9285_DMA_OFF||capacity<1600||capacity>4091||
       t->txd||t->rxd||t->txbuf||t->rxbuf||
       t->txd_phys||t->rxd_phys||t->tx_phys||t->rx_phys)return 0;
    uint64_t hhdm=memory_get_hhdm_offset();
    if(!hhdm||hhdm>UINT64_MAX-UINT32_MAX)return 0;
    for(unsigned i=0;i<4;i++)if(m->pages[i])return 0;
    for(unsigned i=0;i<4;i++){
        m->pages[i]=pmm_alloc_dma32_page();
        if(!m->pages[i]){
            while(i){--i;pmm_free_page(m->pages[i]);m->pages[i]=0;}
            return 0;
        }
        clear_page(hhdm,m->pages[i]);
    }
    t->txd_phys=m->pages[0];t->rxd_phys=m->pages[1];
    t->tx_phys=m->pages[2];t->rx_phys=m->pages[3];
    t->txd=(ar9285_desc *)(uintptr_t)(hhdm+t->txd_phys);
    t->rxd=(ar9285_desc *)(uintptr_t)(hhdm+t->rxd_phys);
    t->txbuf=(uint8_t *)(uintptr_t)(hhdm+t->tx_phys);
    t->rxbuf=(uint8_t *)(uintptr_t)(hhdm+t->rx_phys);
    t->capacity=capacity;
    m->transport=t;
    return 1;
}

int ar9285_dma_memory_release(ar9285_dma_memory *m)
{
    if(!m||!m->transport)return 0;
    ar9285_transport *t=m->transport;
    uint64_t hhdm=memory_get_hhdm_offset();
    if(!hhdm||hhdm>UINT64_MAX-UINT32_MAX||!t->engine||
       t->txd_phys!=m->pages[0]||t->rxd_phys!=m->pages[1]||
       t->tx_phys!=m->pages[2]||t->rx_phys!=m->pages[3])return 0;
    for(unsigned i=0;i<4;i++)if(!m->pages[i])return 0;
    if(!ar9285_transport_stop(t)||t->engine->state!=AR9285_DMA_OFF)return 0;
    t->txd=0;t->rxd=0;t->txbuf=0;t->rxbuf=0;
    t->txd_phys=0;t->rxd_phys=0;t->tx_phys=0;t->rx_phys=0;t->capacity=0;
    for(unsigned i=0;i<4;i++){
        clear_page(hhdm,m->pages[i]);
        pmm_free_page(m->pages[i]);m->pages[i]=0;
    }
    m->transport=0;
    return 1;
}
