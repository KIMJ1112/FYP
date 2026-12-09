#ifndef SG_WIRE_H
#define SG_WIRE_H

#include <stddef.h>
#include <stdint.h>
#include "sg_wire_contract.h"

typedef enum {
    SG_WIRE_OK = 0,
    SG_WIRE_INVALID_ARGUMENT,
    SG_WIRE_INVALID_FIELD,
    SG_WIRE_BAD_LENGTH,
    SG_WIRE_BAD_CRC,
    SG_WIRE_BAD_COBS,
    SG_WIRE_NO_SPACE
} sg_wire_result_t;

/* This is a logical view only. It is never written to or read from the wire. */
typedef struct {
    uint8_t version;
    uint8_t type;
    uint8_t flags;
    uint8_t src;
    uint8_t dst;
    uint32_t boot_id;
    uint32_t seq;
    uint32_t ref_boot_id;
    uint32_t ref_seq;
    uint16_t payload_len;
    const uint8_t *payload;
} sg_packet_t;

uint16_t sg_crc16_ccitt_false(const uint8_t *data, size_t length);
sg_wire_result_t sg_cobs_encode(const uint8_t *input, size_t input_len,
                                uint8_t *output, size_t output_capacity,
                                size_t *output_len);
sg_wire_result_t sg_cobs_decode(const uint8_t *input, size_t input_len,
                                uint8_t *output, size_t output_capacity,
                                size_t *output_len);
sg_wire_result_t sg_packet_encode(const sg_packet_t *packet, uint8_t *output,
                                  size_t output_capacity, size_t *output_len);
sg_wire_result_t sg_packet_decode(const uint8_t *data, size_t length,
                                  sg_packet_t *packet, const uint8_t **payload);
sg_wire_result_t sg_uart_encode(const uint8_t *packet, size_t packet_len,
                                uint8_t *output, size_t output_capacity,
                                size_t *output_len);

#endif
