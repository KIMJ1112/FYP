#include "sg_uart_stream.h"

#include <string.h>

void sg_uart_stream_init(sg_uart_stream_t *stream)
{
    if (stream != NULL) {
        memset(stream, 0, sizeof(*stream));
    }
}

static void finish_frame(sg_uart_stream_t *stream,
                         sg_uart_packet_callback_t callback, void *context)
{
    uint8_t raw[SG_MAX_PACKET_BYTES];
    size_t raw_length = 0u;
    sg_packet_t packet;
    const uint8_t *payload = NULL;

    if (sg_cobs_decode(stream->encoded, stream->encoded_length,
                       raw, sizeof(raw), &raw_length) != SG_WIRE_OK ||
        sg_packet_decode(raw, raw_length, &packet, &payload) != SG_WIRE_OK) {
        ++stream->stats.malformed_frames;
        return;
    }

    ++stream->stats.valid_frames;
    if (callback != NULL) {
        callback(&packet, payload, context);
    }
}

void sg_uart_stream_feed(sg_uart_stream_t *stream,
                         const uint8_t *bytes, size_t length,
                         sg_uart_packet_callback_t callback, void *context)
{
    if (stream == NULL || (bytes == NULL && length != 0u)) {
        return;
    }

    for (size_t index = 0u; index < length; ++index) {
        uint8_t byte = bytes[index];
        if (byte == 0u) {
            if (!stream->discard_until_delimiter && stream->encoded_length != 0u) {
                finish_frame(stream, callback, context);
            }
            stream->encoded_length = 0u;
            stream->discard_until_delimiter = 0u;
        } else if (!stream->discard_until_delimiter) {
            if (stream->encoded_length >= sizeof(stream->encoded)) {
                ++stream->stats.oversized_frames;
                stream->encoded_length = 0u;
                stream->discard_until_delimiter = 1u;
            } else {
                stream->encoded[stream->encoded_length++] = byte;
            }
        }
    }
}
