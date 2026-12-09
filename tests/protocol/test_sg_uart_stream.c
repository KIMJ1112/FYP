#include "sg_uart_stream.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint32_t calls;
    uint8_t last_type;
    uint8_t last_payload[8];
    uint16_t last_payload_length;
} callback_record_t;

static void record_packet(const sg_packet_t *packet, const uint8_t *payload,
                          void *context)
{
    callback_record_t *record = context;
    ++record->calls;
    record->last_type = packet->type;
    record->last_payload_length = packet->payload_len;
    assert(packet->payload_len <= sizeof(record->last_payload));
    for (uint16_t index = 0u; index < packet->payload_len; ++index) {
        record->last_payload[index] = payload[index];
    }
}

static size_t encode_frame(uint8_t type, const uint8_t *payload,
                           uint16_t payload_length, uint8_t *encoded,
                           size_t encoded_capacity)
{
    sg_packet_t packet = {
        .version = SG_PROTOCOL_VERSION,
        .type = type,
        .flags = 0u,
        .src = SG_NODE_HUB,
        .dst = SG_NODE_BRIDGE,
        .boot_id = 0x12345678u,
        .seq = 1u,
        .ref_boot_id = 0u,
        .ref_seq = 0u,
        .payload_len = payload_length,
        .payload = payload,
    };
    uint8_t raw[SG_MAX_PACKET_BYTES];
    size_t raw_length = 0u;
    size_t encoded_length = 0u;
    assert(sg_packet_encode(&packet, raw, sizeof(raw), &raw_length) == SG_WIRE_OK);
    assert(sg_uart_encode(raw, raw_length, encoded, encoded_capacity,
                          &encoded_length) == SG_WIRE_OK);
    return encoded_length;
}

static void test_fragmented_and_concatenated_frames(void)
{
    const uint8_t heartbeat[6] = {1u, 2u, 3u, 4u, 5u, 6u};
    uint8_t first[SG_UART_ENCODED_MAX_BYTES];
    uint8_t second[SG_UART_ENCODED_MAX_BYTES];
    size_t first_length = encode_frame(SG_MSG_HEARTBEAT, heartbeat,
                                       sizeof(heartbeat), first, sizeof(first));
    size_t second_length = encode_frame(SG_MSG_HEARTBEAT, heartbeat,
                                        sizeof(heartbeat), second, sizeof(second));
    sg_uart_stream_t stream;
    callback_record_t record = {0};
    sg_uart_stream_init(&stream);

    sg_uart_stream_feed(&stream, first, 3u, record_packet, &record);
    assert(record.calls == 0u);
    sg_uart_stream_feed(&stream, &first[3], first_length - 3u,
                        record_packet, &record);
    assert(record.calls == 1u);
    assert(record.last_type == SG_MSG_HEARTBEAT);
    assert(record.last_payload_length == sizeof(heartbeat));
    for (size_t index = 0u; index < sizeof(heartbeat); ++index) {
        assert(record.last_payload[index] == heartbeat[index]);
    }

    uint8_t combined[2u * SG_UART_ENCODED_MAX_BYTES];
    for (size_t index = 0u; index < first_length; ++index) combined[index] = first[index];
    for (size_t index = 0u; index < second_length; ++index) combined[first_length + index] = second[index];
    sg_uart_stream_feed(&stream, combined, first_length + second_length,
                        record_packet, &record);
    assert(record.calls == 3u);
    assert(stream.stats.valid_frames == 3u);
    assert(stream.stats.malformed_frames == 0u);
    assert(stream.stats.oversized_frames == 0u);
}

static void test_bad_frame_and_recovery(void)
{
    const uint8_t heartbeat[6] = {0u, 0u, 0u, 0u, 0u, 0u};
    uint8_t valid[SG_UART_ENCODED_MAX_BYTES];
    size_t valid_length = encode_frame(SG_MSG_HEARTBEAT, heartbeat,
                                       sizeof(heartbeat), valid, sizeof(valid));
    sg_uart_stream_t stream;
    callback_record_t record = {0};
    sg_uart_stream_init(&stream);

    const uint8_t invalid[] = {0x02u, 0x00u};
    sg_uart_stream_feed(&stream, invalid, sizeof(invalid), record_packet, &record);
    assert(stream.stats.malformed_frames == 1u);

    uint8_t corrupt[SG_UART_ENCODED_MAX_BYTES];
    for (size_t index = 0u; index < valid_length; ++index) corrupt[index] = valid[index];
    corrupt[valid_length - 2u] ^= 0x01u;
    sg_uart_stream_feed(&stream, corrupt, valid_length, record_packet, &record);
    assert(stream.stats.malformed_frames == 2u);

    sg_uart_stream_feed(&stream, valid, valid_length, record_packet, &record);
    assert(record.calls == 1u);
    assert(stream.stats.valid_frames == 1u);
}

static void test_oversized_frame_discard(void)
{
    sg_uart_stream_t stream;
    callback_record_t record = {0};
    uint8_t oversized[SG_UART_ENCODED_MAX_BYTES + 12u];
    for (size_t index = 0u; index + 1u < sizeof(oversized); ++index) {
        oversized[index] = 0x11u;
    }
    oversized[sizeof(oversized) - 1u] = 0u;
    sg_uart_stream_init(&stream);
    sg_uart_stream_feed(&stream, oversized, sizeof(oversized), record_packet, &record);
    assert(stream.stats.oversized_frames == 1u);
    assert(record.calls == 0u);
    assert(stream.discard_until_delimiter == 0u);
    assert(stream.encoded_length == 0u);
}

int main(void)
{
    test_fragmented_and_concatenated_frames();
    test_bad_frame_and_recovery();
    test_oversized_frame_discard();
    puts("UART stream parser tests passed");
    return 0;
}
