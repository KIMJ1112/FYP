#ifndef SG_UART_STREAM_H
#define SG_UART_STREAM_H

#include <stddef.h>
#include <stdint.h>

#include "sg_wire.h"

#define SG_UART_ENCODED_MAX_BYTES (SG_MAX_PACKET_BYTES + 2u)

typedef struct {
    uint32_t valid_frames;
    uint32_t malformed_frames;
    uint32_t oversized_frames;
} sg_uart_stream_stats_t;

typedef struct {
    uint8_t encoded[SG_UART_ENCODED_MAX_BYTES];
    size_t encoded_length;
    uint8_t discard_until_delimiter;
    sg_uart_stream_stats_t stats;
} sg_uart_stream_t;

typedef void (*sg_uart_packet_callback_t)(const sg_packet_t *packet,
                                          const uint8_t *payload,
                                          void *context);

void sg_uart_stream_init(sg_uart_stream_t *stream);
void sg_uart_stream_feed(sg_uart_stream_t *stream,
                         const uint8_t *bytes, size_t length,
                         sg_uart_packet_callback_t callback, void *context);

#endif
