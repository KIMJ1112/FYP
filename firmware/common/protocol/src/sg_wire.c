#include "sg_wire.h"

#include <string.h>

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u16_le(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void write_u32_le(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static int valid_node_id(uint8_t node_id)
{
    return (node_id >= SG_NODE_HUB && node_id <= SG_NODE_CLOUD) ||
           (node_id >= 16u && node_id <= 31u);
}

uint16_t sg_crc16_ccitt_false(const uint8_t *data, size_t length)
{
    uint16_t crc = 0xFFFFu;
    if (data == NULL && length != 0u) {
        return 0u;
    }
    for (size_t i = 0; i < length; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t bit = 0; bit < 8u; ++bit) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

sg_wire_result_t sg_cobs_encode(const uint8_t *input, size_t input_len,
                                uint8_t *output, size_t output_capacity,
                                size_t *output_len)
{
    if (output_len == NULL || output == NULL || (input == NULL && input_len != 0u)) {
        return SG_WIRE_INVALID_ARGUMENT;
    }
    if (output_capacity == 0u) {
        return SG_WIRE_NO_SPACE;
    }

    size_t read_index = 0u;
    size_t write_index = 1u;
    size_t code_index = 0u;
    uint8_t code = 1u;
    while (read_index < input_len) {
        if (input[read_index] == 0u) {
            if (code_index >= output_capacity) {
                return SG_WIRE_NO_SPACE;
            }
            output[code_index] = code;
            code = 1u;
            code_index = write_index++;
            if (write_index > output_capacity) {
                return SG_WIRE_NO_SPACE;
            }
            ++read_index;
        } else {
            if (write_index >= output_capacity) {
                return SG_WIRE_NO_SPACE;
            }
            output[write_index++] = input[read_index++];
            ++code;
            if (code == 0xFFu) {
                output[code_index] = code;
                code = 1u;
                code_index = write_index++;
                if (write_index > output_capacity) {
                    return SG_WIRE_NO_SPACE;
                }
            }
        }
    }
    if (code_index >= output_capacity) {
        return SG_WIRE_NO_SPACE;
    }
    output[code_index] = code;
    *output_len = write_index;
    return SG_WIRE_OK;
}

sg_wire_result_t sg_cobs_decode(const uint8_t *input, size_t input_len,
                                uint8_t *output, size_t output_capacity,
                                size_t *output_len)
{
    if (output_len == NULL || output == NULL || input == NULL || input_len == 0u) {
        return SG_WIRE_INVALID_ARGUMENT;
    }
    size_t read_index = 0u;
    size_t write_index = 0u;
    while (read_index < input_len) {
        uint8_t code = input[read_index++];
        if (code == 0u || (size_t)(code - 1u) > input_len - read_index) {
            return SG_WIRE_BAD_COBS;
        }
        size_t copy_count = (size_t)code - 1u;
        if (copy_count > output_capacity - write_index) {
            return SG_WIRE_NO_SPACE;
        }
        memcpy(output + write_index, input + read_index, copy_count);
        read_index += copy_count;
        write_index += copy_count;
        if (code != 0xFFu && read_index < input_len) {
            if (write_index >= output_capacity) {
                return SG_WIRE_NO_SPACE;
            }
            output[write_index++] = 0u;
        }
    }
    *output_len = write_index;
    return SG_WIRE_OK;
}

sg_wire_result_t sg_packet_encode(const sg_packet_t *packet, uint8_t *output,
                                 size_t output_capacity, size_t *output_len)
{
    if (packet == NULL || output == NULL || output_len == NULL ||
        (packet->payload == NULL && packet->payload_len != 0u)) {
        return SG_WIRE_INVALID_ARGUMENT;
    }
    uint16_t expected_payload_len = 0u;
    int known_message = sg_payload_size_for_type(packet->type, &expected_payload_len);
    if (packet->version != SG_PROTOCOL_VERSION || packet->boot_id == 0u ||
        packet->seq == 0u || !valid_node_id(packet->src) || !valid_node_id(packet->dst) ||
        (packet->flags & (uint8_t)~SG_FLAG_ACK_REQUESTED) != 0u ||
        packet->payload_len > SG_MAX_PAYLOAD_BYTES ||
        (known_message && packet->payload_len != expected_payload_len)) {
        return SG_WIRE_INVALID_FIELD;
    }
    size_t total = SG_HEADER_BYTES + packet->payload_len + SG_CRC_BYTES;
    if (total > output_capacity) {
        return SG_WIRE_NO_SPACE;
    }

    output[0] = packet->version;
    output[1] = packet->type;
    output[2] = packet->flags;
    output[3] = packet->src;
    output[4] = packet->dst;
    output[5] = 0u;
    write_u16_le(output + 6u, packet->payload_len);
    write_u32_le(output + 8u, packet->boot_id);
    write_u32_le(output + 12u, packet->seq);
    write_u32_le(output + 16u, packet->ref_boot_id);
    write_u32_le(output + 20u, packet->ref_seq);
    if (packet->payload_len != 0u) {
        memcpy(output + SG_HEADER_BYTES, packet->payload, packet->payload_len);
    }
    uint16_t crc = sg_crc16_ccitt_false(output, SG_HEADER_BYTES + packet->payload_len);
    write_u16_le(output + SG_HEADER_BYTES + packet->payload_len, crc);
    *output_len = total;
    return SG_WIRE_OK;
}

sg_wire_result_t sg_packet_decode(const uint8_t *data, size_t length,
                                  sg_packet_t *packet, const uint8_t **payload)
{
    if (data == NULL || packet == NULL || payload == NULL) {
        return SG_WIRE_INVALID_ARGUMENT;
    }
    if (length < SG_HEADER_BYTES + SG_CRC_BYTES || length > SG_MAX_PACKET_BYTES) {
        return SG_WIRE_BAD_LENGTH;
    }
    uint16_t payload_len = read_u16_le(data + 6u);
    if (payload_len > SG_MAX_PAYLOAD_BYTES ||
        length != SG_HEADER_BYTES + (size_t)payload_len + SG_CRC_BYTES) {
        return SG_WIRE_BAD_LENGTH;
    }
    if (data[5] != 0u) {
        return SG_WIRE_INVALID_FIELD;
    }
    uint16_t expected_crc = read_u16_le(data + SG_HEADER_BYTES + payload_len);
    if (sg_crc16_ccitt_false(data, SG_HEADER_BYTES + payload_len) != expected_crc) {
        return SG_WIRE_BAD_CRC;
    }
    uint16_t expected_payload_len = 0u;
    int known_message = sg_payload_size_for_type(data[1], &expected_payload_len);
    if (data[0] != SG_PROTOCOL_VERSION || read_u32_le(data + 8u) == 0u ||
        read_u32_le(data + 12u) == 0u || !valid_node_id(data[3]) ||
        !valid_node_id(data[4]) || (data[2] & (uint8_t)~SG_FLAG_ACK_REQUESTED) != 0u ||
        (known_message && payload_len != expected_payload_len)) {
        return SG_WIRE_INVALID_FIELD;
    }

    packet->version = data[0];
    packet->type = data[1];
    packet->flags = data[2];
    packet->src = data[3];
    packet->dst = data[4];
    packet->boot_id = read_u32_le(data + 8u);
    packet->seq = read_u32_le(data + 12u);
    packet->ref_boot_id = read_u32_le(data + 16u);
    packet->ref_seq = read_u32_le(data + 20u);
    packet->payload_len = payload_len;
    *payload = data + SG_HEADER_BYTES;
    packet->payload = *payload;
    return SG_WIRE_OK;
}

sg_wire_result_t sg_uart_encode(const uint8_t *packet, size_t packet_len,
                                uint8_t *output, size_t output_capacity,
                                size_t *output_len)
{
    if (packet_len > SG_MAX_PACKET_BYTES || output == NULL || output_len == NULL) {
        return SG_WIRE_INVALID_ARGUMENT;
    }
    size_t encoded_len = 0u;
    sg_wire_result_t result = sg_cobs_encode(packet, packet_len, output,
                                             output_capacity, &encoded_len);
    if (result != SG_WIRE_OK) {
        return result;
    }
    if (encoded_len >= output_capacity) {
        return SG_WIRE_NO_SPACE;
    }
    output[encoded_len] = 0u;
    *output_len = encoded_len + 1u;
    return SG_WIRE_OK;
}
