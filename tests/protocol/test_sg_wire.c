#include "sg_wire.h"
#include "sg_golden_vectors.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_crc(void)
{
    static const uint8_t check[] = "123456789";
    assert(sg_crc16_ccitt_false(check, 9u) == 0x29B1u);
}

static void test_golden_vectors(void)
{
    uint8_t encoded[SG_MAX_PACKET_BYTES];
    uint8_t uart[SG_MAX_PACKET_BYTES + 3u];
    uint8_t decoded[SG_MAX_PACKET_BYTES];
    size_t encoded_len = 0u;
    size_t uart_len = 0u;
    size_t decoded_len = 0u;

    for (size_t i = 0; i < SG_GOLDEN_VECTOR_COUNT; ++i) {
        const sg_golden_vector_t *vector = &sg_golden_vectors[i];
        sg_packet_t packet;
        const uint8_t *payload = NULL;
        assert(sg_packet_decode(vector->packet, vector->packet_len, &packet, &payload) == SG_WIRE_OK);
        assert(payload == vector->packet + SG_HEADER_BYTES);
        assert(packet.payload_len == vector->packet_len - SG_HEADER_BYTES - SG_CRC_BYTES);

        assert(sg_packet_encode(&packet, encoded, sizeof(encoded), &encoded_len) == SG_WIRE_OK);
        assert(encoded_len == vector->packet_len);
        assert(memcmp(encoded, vector->packet, encoded_len) == 0);

        assert(sg_uart_encode(vector->packet, vector->packet_len, uart, sizeof(uart), &uart_len) == SG_WIRE_OK);
        assert(uart_len == vector->uart_len);
        assert(memcmp(uart, vector->uart, uart_len) == 0);
        assert(sg_cobs_decode(vector->uart, vector->uart_len - 1u, decoded,
                              sizeof(decoded), &decoded_len) == SG_WIRE_OK);
        assert(decoded_len == vector->packet_len);
        assert(memcmp(decoded, vector->packet, decoded_len) == 0);
    }
}

static void test_cobs_boundaries(void)
{
    const uint8_t input[] = {0x11u, 0u, 0x22u};
    const uint8_t expected[] = {0x02u, 0x11u, 0x02u, 0x22u};
    uint8_t encoded[8];
    uint8_t decoded[8];
    size_t encoded_len = 0u;
    size_t decoded_len = 0u;
    assert(sg_cobs_encode(input, sizeof(input), encoded, sizeof(encoded), &encoded_len) == SG_WIRE_OK);
    assert(encoded_len == sizeof(expected));
    assert(memcmp(encoded, expected, sizeof(expected)) == 0);
    assert(sg_cobs_decode(encoded, encoded_len, decoded, sizeof(decoded), &decoded_len) == SG_WIRE_OK);
    assert(decoded_len == sizeof(input));
    assert(memcmp(decoded, input, sizeof(input)) == 0);

    const uint8_t malformed[] = {0x03u, 0x01u};
    assert(sg_cobs_decode(malformed, sizeof(malformed), decoded, sizeof(decoded), &decoded_len) == SG_WIRE_BAD_COBS);
    assert(sg_cobs_encode(input, sizeof(input), encoded, 2u, &encoded_len) == SG_WIRE_NO_SPACE);
}

static void test_rejection_and_maximum(void)
{
    uint8_t packet_bytes[SG_MAX_PACKET_BYTES];
    uint8_t payload[SG_MAX_PAYLOAD_BYTES];
    memset(payload, 0xA5, sizeof(payload));
    sg_packet_t packet = {
        .version = SG_PROTOCOL_VERSION,
        .type = 250u,
        .flags = 0u,
        .src = SG_NODE_HUB,
        .dst = SG_NODE_BRIDGE,
        .boot_id = 1u,
        .seq = 1u,
        .payload_len = SG_MAX_PAYLOAD_BYTES,
        .payload = payload,
    };
    size_t packet_len = 0u;
    assert(sg_packet_encode(&packet, packet_bytes, sizeof(packet_bytes), &packet_len) == SG_WIRE_OK);
    assert(packet_len == SG_MAX_PACKET_BYTES);

    packet.type = SG_MSG_HEARTBEAT;
    packet.payload_len = SG_MAX_PAYLOAD_BYTES;
    assert(sg_packet_encode(&packet, packet_bytes, sizeof(packet_bytes), &packet_len) == SG_WIRE_INVALID_FIELD);

    const sg_golden_vector_t *vector = &sg_golden_vectors[0];
    uint8_t damaged[SG_MAX_PACKET_BYTES];
    sg_packet_t view;
    const uint8_t *view_payload = NULL;
    memcpy(damaged, vector->packet, vector->packet_len);
    damaged[vector->packet_len - 1u] ^= 0x01u;
    assert(sg_packet_decode(damaged, vector->packet_len, &view, &view_payload) == SG_WIRE_BAD_CRC);

    memcpy(damaged, vector->packet, vector->packet_len);
    damaged[5] = 1u;
    assert(sg_packet_decode(damaged, vector->packet_len, &view, &view_payload) == SG_WIRE_INVALID_FIELD);

    assert(sg_packet_decode(vector->packet, vector->packet_len - 1u, &view, &view_payload) == SG_WIRE_BAD_LENGTH);
}

int main(void)
{
    test_crc();
    test_golden_vectors();
    test_cobs_boundaries();
    test_rejection_and_maximum();
    puts("C wire codec tests passed");
    return 0;
}
