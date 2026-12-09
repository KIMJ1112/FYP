#!/usr/bin/env python3
"""Generate shared wire constants and vector fixtures from wire_contract.json."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[2]
CONTRACT_PATH = ROOT / "protocol" / "wire_contract.json"


def upper_name(value: str) -> str:
    return re.sub(r"[^A-Za-z0-9]+", "_", value).strip("_").upper()


def field_width(field_type: str, contract: dict[str, Any]) -> int:
    scalar_widths = {"u8": 1, "u16": 2, "u32": 4, "i32": 4, "bytes16": 16}
    if field_type in scalar_widths:
        return scalar_widths[field_type]
    if field_type in contract.get("payloads", {}):
        return payload_width(contract["payloads"][field_type], contract)
    if field_type == "channel_record":
        return payload_width(contract["channel_record"], contract)
    raise ValueError(f"Unsupported wire type: {field_type}")


def payload_width(fields: list[list[str]], contract: dict[str, Any]) -> int:
    return sum(field_width(field_type, contract) for _, field_type in fields)


def validate(contract: dict[str, Any], vectors: dict[str, Any]) -> dict[str, int]:
    header_width = sum({"u8": 1, "u16": 2, "u32": 4, "i32": 4}[kind] for _, kind in contract["header"])
    if header_width != contract["header_bytes"]:
        raise ValueError(f"Header fields total {header_width}, declared {contract['header_bytes']}")
    if contract["max_packet_bytes"] != contract["header_bytes"] + contract["max_payload_bytes"] + contract["crc_bytes"]:
        raise ValueError("max_packet_bytes does not equal header + max payload + CRC")

    message_ids = list(contract["messages"].values())
    if len(message_ids) != len(set(message_ids)):
        raise ValueError("Message IDs must be unique")
    layout: dict[str, int] = {}
    for name, fields in contract["payloads"].items():
        size = payload_width(fields, contract)
        if size > contract["max_payload_bytes"]:
            raise ValueError(f"Payload {name} exceeds packet maximum")
        layout[name] = size

    names_by_id = {value: name for name, value in contract["messages"].items()}
    for vector in vectors["vectors"]:
        packet = bytes.fromhex(vector["packet_hex"])
        uart = bytes.fromhex(vector["uart_hex"])
        payload = bytes.fromhex(vector["payload_hex"])
        if len(packet) < contract["header_bytes"] + contract["crc_bytes"]:
            raise ValueError(f"{vector['name']}: packet is shorter than header and CRC")
        declared = int.from_bytes(packet[6:8], contract["endianness"])
        message_name = names_by_id.get(packet[1])
        if message_name is None:
            raise ValueError(f"{vector['name']}: packet uses unknown message ID {packet[1]}")
        if declared != layout[message_name]:
            raise ValueError(f"{vector['name']}: payload size does not match {message_name} layout")
        if declared != len(payload) or len(packet) != contract["header_bytes"] + declared + contract["crc_bytes"]:
            raise ValueError(f"{vector['name']}: packet length does not match payload length")
        if packet[24:-2] != payload:
            raise ValueError(f"{vector['name']}: payload_hex differs from packet payload")
        if not uart or uart[-1] != 0:
            raise ValueError(f"{vector['name']}: UART frame must end with COBS delimiter 0")
    return layout


def emit_header(contract: dict[str, Any], layout: dict[str, int]) -> str:
    lines = [
        "/* Generated from protocol/wire_contract.json. Do not edit by hand. */",
        "#ifndef SG_WIRE_CONTRACT_H",
        "#define SG_WIRE_CONTRACT_H",
        "#include <stdint.h>",
        f"#define SG_PROTOCOL_VERSION {contract['version']}u",
        f"#define SG_HEADER_BYTES {contract['header_bytes']}u",
        f"#define SG_CRC_BYTES {contract['crc_bytes']}u",
        f"#define SG_MAX_PAYLOAD_BYTES {contract['max_payload_bytes']}u",
        f"#define SG_MAX_PACKET_BYTES {contract['max_packet_bytes']}u",
        f"#define SG_UART_BAUD {contract['uart']['baud']}u",
        "",
    ]

    groups = [
        ("SG_NODE", contract["nodes"]),
        ("SG_MSG", contract["messages"]),
        ("SG_FLAG", contract["flags"]),
    ]
    for prefix, entries in groups:
        for name, value in entries.items():
            if isinstance(value, int):
                lines.append(f"#define {prefix}_{upper_name(name)} {value}u")
    for group_name, entries in contract["enums"].items():
        prefix = "SG_" + upper_name(group_name)
        for name, value in entries.items():
            if isinstance(value, int):
                lines.append(f"#define {prefix}_{upper_name(name)} {value}u")
    lines.extend(["", "/* Fixed payload sizes derived from the field list. */"])
    for name, size in layout.items():
        lines.append(f"#define SG_PAYLOAD_BYTES_{upper_name(name)} {size}u")
    lines.extend(
        [
            "",
            "static inline int sg_payload_size_for_type(uint8_t type, uint16_t *size)",
            "{",
            "    if (size == 0) return 0;",
            "    switch (type) {",
        ]
    )
    for name, message_type in contract["messages"].items():
        if name in layout:
            lines.append(
                f"    case SG_MSG_{upper_name(name)}: *size = SG_PAYLOAD_BYTES_{upper_name(name)}; return 1;"
            )
    lines.extend(["    default: return 0;", "    }", "}"])
    lines.extend(["", "#endif", ""])
    return "\n".join(lines)


def emit_python(contract: dict[str, Any], layout: dict[str, int]) -> str:
    groups = {
        "NODES": contract["nodes"],
        "MESSAGES": contract["messages"],
        "FLAGS": contract["flags"],
        **{upper_name(name): values for name, values in contract["enums"].items()},
        "PAYLOAD_BYTES": layout,
    }
    return (
        '"""Generated from protocol/wire_contract.json. Do not edit by hand."""\n\n'
        f"PROTOCOL_VERSION = {contract['version']}\n"
        f"HEADER_BYTES = {contract['header_bytes']}\n"
        f"CRC_BYTES = {contract['crc_bytes']}\n"
        f"MAX_PAYLOAD_BYTES = {contract['max_payload_bytes']}\n"
        f"MAX_PACKET_BYTES = {contract['max_packet_bytes']}\n"
        f"UART_BAUD = {contract['uart']['baud']}\n"
        + "\n".join(f"{name} = {values!r}" for name, values in groups.items())
        + "\n"
    )


def emit_typescript(contract: dict[str, Any], layout: dict[str, int]) -> str:
    groups = {
        "nodes": contract["nodes"],
        "messages": contract["messages"],
        "flags": contract["flags"],
        **{name: values for name, values in contract["enums"].items()},
        "payloadBytes": layout,
    }
    lines = ["// Generated from protocol/wire_contract.json. Do not edit by hand."]
    lines.extend(
        [
            f"export const PROTOCOL_VERSION = {contract['version']} as const;",
            f"export const HEADER_BYTES = {contract['header_bytes']} as const;",
            f"export const CRC_BYTES = {contract['crc_bytes']} as const;",
            f"export const MAX_PAYLOAD_BYTES = {contract['max_payload_bytes']} as const;",
            f"export const MAX_PACKET_BYTES = {contract['max_packet_bytes']} as const;",
            f"export const UART_BAUD = {contract['uart']['baud']} as const;",
        ]
    )
    for name, value in groups.items():
        lines.append(f"export const {name} = {json.dumps(value, indent=2)} as const;")
    return "\n\n".join(lines) + "\n"


def c_array(name: str, data: bytes) -> str:
    values = ", ".join(f"0x{byte:02x}" for byte in data)
    return f"static const uint8_t {name}[] = {{{values}}};\n"


def emit_vectors(vectors: dict[str, Any]) -> str:
    lines = [
        "/* Generated from protocol/golden_vectors.json. Do not edit by hand. */",
        "#ifndef SG_GOLDEN_VECTORS_H",
        "#define SG_GOLDEN_VECTORS_H",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "typedef struct { const char *name; const uint8_t *packet; size_t packet_len; const uint8_t *uart; size_t uart_len; } sg_golden_vector_t;",
    ]
    entries = []
    for index, vector in enumerate(vectors["vectors"]):
        stem = f"sg_golden_{index}"
        packet = bytes.fromhex(vector["packet_hex"])
        uart = bytes.fromhex(vector["uart_hex"])
        lines.append(c_array(stem + "_packet", packet))
        lines.append(c_array(stem + "_uart", uart))
        entries.append(
            f'    {{"{vector["name"]}", {stem}_packet, sizeof({stem}_packet), {stem}_uart, sizeof({stem}_uart)}}'
        )
    lines.append("static const sg_golden_vector_t sg_golden_vectors[] = {\n" + ",\n".join(entries) + "\n};")
    lines.append("#define SG_GOLDEN_VECTOR_COUNT (sizeof(sg_golden_vectors) / sizeof(sg_golden_vectors[0]))")
    lines.extend(["#endif", ""])
    return "\n".join(lines)


def outputs(contract: dict[str, Any], vectors: dict[str, Any]) -> dict[Path, str]:
    layout = validate(contract, vectors)
    return {
        ROOT / "firmware/common/protocol/include/sg_wire_contract.h": emit_header(contract, layout),
        ROOT / "protocol/python/sg_wire_contract.py": emit_python(contract, layout),
        ROOT / "protocol/typescript/sg_wire_contract.ts": emit_typescript(contract, layout),
        ROOT / "protocol/generated/payload_layout.json": json.dumps(layout, indent=2) + "\n",
        ROOT / "protocol/generated/sg_golden_vectors.h": emit_vectors(vectors),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="fail if generated files are stale")
    args = parser.parse_args()
    contract = json.loads(CONTRACT_PATH.read_text(encoding="utf-8"))
    vectors = json.loads((ROOT / "protocol/golden_vectors.json").read_text(encoding="utf-8"))
    generated = outputs(contract, vectors)
    stale = []
    for path, content in generated.items():
        if args.check:
            if not path.is_file() or path.read_text(encoding="utf-8") != content:
                stale.append(path.relative_to(ROOT).as_posix())
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content, encoding="utf-8", newline="\n")
            print(f"generated {path.relative_to(ROOT).as_posix()}")
    if stale:
        print("stale generated files: " + ", ".join(stale), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
