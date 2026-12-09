"""Python reference codec for Smart Studio Guardian wire protocol v1."""

from __future__ import annotations

from dataclasses import dataclass

from sg_wire_contract import (
    CRC_BYTES,
    HEADER_BYTES,
    MAX_PACKET_BYTES,
    MAX_PAYLOAD_BYTES,
    MESSAGES,
    NODES,
    PAYLOAD_BYTES,
    PROTOCOL_VERSION,
)


class WireError(ValueError):
    """Raised when a packet violates the v1 wire contract."""


@dataclass(frozen=True)
class Packet:
    version: int
    message_type: int
    flags: int
    src: int
    dst: int
    boot_id: int
    seq: int
    ref_boot_id: int = 0
    ref_seq: int = 0
    payload: bytes = b""


def crc16_ccitt_false(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def cobs_encode(data: bytes) -> bytes:
    output = bytearray([0])
    code_index = 0
    code = 1
    for byte in data:
        if byte == 0:
            output[code_index] = code
            code_index = len(output)
            output.append(0)
            code = 1
        else:
            output.append(byte)
            code += 1
            if code == 0xFF:
                output[code_index] = code
                code_index = len(output)
                output.append(0)
                code = 1
    output[code_index] = code
    return bytes(output)


def cobs_decode(data: bytes) -> bytes:
    if not data:
        raise WireError("empty COBS frame")
    output = bytearray()
    index = 0
    while index < len(data):
        code = data[index]
        index += 1
        end = index + code - 1
        if code == 0 or end > len(data):
            raise WireError("malformed COBS frame")
        output.extend(data[index:end])
        index = end
        if code != 0xFF and index < len(data):
            output.append(0)
    return bytes(output)


def _valid_node(node_id: int) -> bool:
    return node_id in NODES.values() or 16 <= node_id <= 31


def _validate(packet: Packet) -> None:
    if packet.version != PROTOCOL_VERSION:
        raise WireError("unsupported protocol version")
    if not (0 <= packet.message_type <= 0xFF):
        raise WireError("message type must fit u8")
    if not (0 <= packet.flags <= 0xFF) or packet.flags & ~1:
        raise WireError("unsupported header flags")
    if not _valid_node(packet.src) or not _valid_node(packet.dst):
        raise WireError("invalid node id")
    if not (1 <= packet.boot_id <= 0xFFFFFFFF) or not (1 <= packet.seq <= 0xFFFFFFFF):
        raise WireError("boot_id and seq must be nonzero u32 values")
    if not (0 <= packet.ref_boot_id <= 0xFFFFFFFF and 0 <= packet.ref_seq <= 0xFFFFFFFF):
        raise WireError("reference fields must be u32 values")
    if len(packet.payload) > MAX_PAYLOAD_BYTES:
        raise WireError("payload exceeds protocol maximum")
    known_size = validate_payload(packet.message_type, packet.payload)
    if known_size is False:
        raise WireError("payload length does not match message contract")


def validate_payload(message_type: int, payload: bytes) -> int | None | bool:
    """Return fixed payload length, None for unknown types, or False for invalid length."""
    name = next((key for key, value in MESSAGES.items() if value == message_type), None)
    if name is None:
        return None
    expected = PAYLOAD_BYTES.get(name)
    if expected is None:
        raise WireError(f"missing generated payload layout for {name}")
    return expected if len(payload) == expected else False


def encode_packet(packet: Packet) -> bytes:
    _validate(packet)
    payload_len = len(packet.payload)
    header = bytearray(HEADER_BYTES)
    header[0] = packet.version
    header[1] = packet.message_type
    header[2] = packet.flags
    header[3] = packet.src
    header[4] = packet.dst
    header[5] = 0
    header[6:8] = payload_len.to_bytes(2, "little")
    header[8:12] = packet.boot_id.to_bytes(4, "little")
    header[12:16] = packet.seq.to_bytes(4, "little")
    header[16:20] = packet.ref_boot_id.to_bytes(4, "little")
    header[20:24] = packet.ref_seq.to_bytes(4, "little")
    body = bytes(header) + packet.payload
    return body + crc16_ccitt_false(body).to_bytes(CRC_BYTES, "little")


def decode_packet(data: bytes) -> Packet:
    if len(data) < HEADER_BYTES + CRC_BYTES or len(data) > MAX_PACKET_BYTES:
        raise WireError("packet length out of range")
    payload_len = int.from_bytes(data[6:8], "little")
    if payload_len > MAX_PAYLOAD_BYTES or len(data) != HEADER_BYTES + payload_len + CRC_BYTES:
        raise WireError("declared payload length mismatch")
    if data[5] != 0:
        raise WireError("reserved header byte must be zero")
    if crc16_ccitt_false(data[:-CRC_BYTES]) != int.from_bytes(data[-CRC_BYTES:], "little"):
        raise WireError("CRC mismatch")
    packet = Packet(
        version=data[0],
        message_type=data[1],
        flags=data[2],
        src=data[3],
        dst=data[4],
        boot_id=int.from_bytes(data[8:12], "little"),
        seq=int.from_bytes(data[12:16], "little"),
        ref_boot_id=int.from_bytes(data[16:20], "little"),
        ref_seq=int.from_bytes(data[20:24], "little"),
        payload=data[HEADER_BYTES:-CRC_BYTES],
    )
    _validate(packet)
    return packet


def encode_uart(packet: Packet) -> bytes:
    return cobs_encode(encode_packet(packet)) + b"\x00"


def decode_uart(frame: bytes) -> Packet:
    if not frame or frame[-1] != 0 or b"\x00" in frame[:-1]:
        raise WireError("UART frame must have one trailing zero delimiter")
    return decode_packet(cobs_decode(frame[:-1]))
