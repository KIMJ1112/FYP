#ifndef HUB_LINK_H
#define HUB_LINK_H

#include <stddef.h>
#include <stdint.h>

#include "sg_wire.h"

typedef struct {
    uint32_t rx_bytes;
    uint32_t rx_frames;
    uint32_t rx_malformed_frames;
    uint32_t rx_oversized_frames;
    uint32_t rx_overflows;
    uint32_t rx_restarts;
    uint32_t tx_frames;
    uint32_t tx_drops;
    uint32_t uart_errors;
} hub_link_stats_t;

/* Initializes USART1 and circular RX DMA; call before starting the scheduler. */
int hub_link_init(void);
/* Accepts a raw contract packet and copies its COBS frame into a bounded TX queue. */
int hub_link_send_packet(const uint8_t *packet, size_t packet_length);
/* LinkTask only: drain bounded RX work, parse packets, and start pending TX DMA. */
void hub_link_step(void);
void hub_link_get_stats(hub_link_stats_t *stats);

/* Called only by the corresponding STM32 interrupt vector handlers. */
void hub_link_uart1_irq(void);
void hub_link_rx_dma_irq(void);
void hub_link_tx_dma_irq(void);

#endif
