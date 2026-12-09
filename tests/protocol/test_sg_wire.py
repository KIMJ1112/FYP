import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "protocol" / "python"))

from sg_wire import (  # noqa: E402
    Packet,
    WireError,
    cobs_decode,
    cobs_encode,
    crc16_ccitt_false,
    decode_packet,
    decode_uart,
    encode_packet,
    encode_uart,
)
from sg_wire_contract import MESSAGES, PROTOCOL_VERSION  # noqa: E402


class WireCodecTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.vectors = json.loads((ROOT / "protocol/golden_vectors.json").read_text(encoding="utf-8"))["vectors"]

    def test_crc_check_value(self):
        self.assertEqual(crc16_ccitt_false(b"123456789"), 0x29B1)

    def test_golden_packets_round_trip(self):
        for vector in self.vectors:
            with self.subTest(vector=vector["name"]):
                raw = bytes.fromhex(vector["packet_hex"])
                uart = bytes.fromhex(vector["uart_hex"])
                packet = decode_packet(raw)
                self.assertEqual(packet.payload.hex(), vector["payload_hex"])
                self.assertEqual(encode_packet(packet), raw)
                self.assertEqual(encode_uart(packet), uart)
                self.assertEqual(decode_uart(uart), packet)
                self.assertEqual(cobs_decode(uart[:-1]), raw)

    def test_cobs_zero_and_empty_boundaries(self):
        for value in (b"", b"\x00", b"\x11\x00\x22", bytes(range(1, 255))):
            with self.subTest(value_length=len(value)):
                self.assertEqual(cobs_decode(cobs_encode(value)), value)

    def test_crc_reserved_and_length_rejected(self):
        raw = bytearray.fromhex(self.vectors[0]["packet_hex"])
        damaged_crc = bytearray(raw)
        damaged_crc[-1] ^= 1
        with self.assertRaisesRegex(WireError, "CRC"):
            decode_packet(bytes(damaged_crc))
        damaged_reserved = bytearray(raw)
        damaged_reserved[5] = 1
        with self.assertRaisesRegex(WireError, "reserved"):
            decode_packet(bytes(damaged_reserved))
        with self.assertRaisesRegex(WireError, "length"):
            decode_packet(bytes(raw[:-1]))

    def test_invalid_packet_fields_and_known_payload_size(self):
        base = decode_packet(bytes.fromhex(self.vectors[0]["packet_hex"]))
        with self.assertRaisesRegex(WireError, "version"):
            encode_packet(Packet(**{**base.__dict__, "version": 2}))
        with self.assertRaisesRegex(WireError, "seq"):
            encode_packet(Packet(**{**base.__dict__, "seq": 0}))
        with self.assertRaisesRegex(WireError, "payload length"):
            encode_packet(Packet(**{**base.__dict__, "payload": b"\x00"}))

    def test_unknown_message_type_can_be_skipped(self):
        packet = Packet(PROTOCOL_VERSION, 200, 0, 1, 2, 1, 1, payload=b"opaque")
        self.assertEqual(decode_packet(encode_packet(packet)), packet)

    def test_known_payload_sizes_follow_generated_contract(self):
        self.assertIn("HEARTBEAT", MESSAGES)
        self.assertEqual(len(bytes.fromhex(self.vectors[0]["payload_hex"])), 6)


if __name__ == "__main__":
    unittest.main()
