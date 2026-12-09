// Reference codec for Smart Studio Guardian wire protocol v1.
import {
  CRC_BYTES,
  HEADER_BYTES,
  MAX_PACKET_BYTES,
  MAX_PAYLOAD_BYTES,
  MESSAGES,
  NODES,
  PAYLOAD_BYTES,
  PROTOCOL_VERSION,
} from "./sg_wire_contract";

export interface Packet {
  version: number;
  messageType: number;
  flags: number;
  src: number;
  dst: number;
  bootId: number;
  seq: number;
  refBootId?: number;
  refSeq?: number;
  payload: Uint8Array;
}

export class WireError extends Error {}

const u32 = (value: number): boolean => Number.isInteger(value) && value >= 0 && value <= 0xffffffff;

export function crc16CcittFalse(data: Uint8Array): number {
  let crc = 0xffff;
  for (const byte of data) {
    crc ^= byte << 8;
    for (let bit = 0; bit < 8; bit += 1) {
      crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff;
    }
  }
  return crc;
}

export function cobsEncode(data: Uint8Array): Uint8Array {
  const out: number[] = [0];
  let codeIndex = 0;
  let code = 1;
  for (const byte of data) {
    if (byte === 0) {
      out[codeIndex] = code;
      codeIndex = out.length;
      out.push(0);
      code = 1;
    } else {
      out.push(byte);
      code += 1;
      if (code === 0xff) {
        out[codeIndex] = code;
        codeIndex = out.length;
        out.push(0);
        code = 1;
      }
    }
  }
  out[codeIndex] = code;
  return Uint8Array.from(out);
}

export function cobsDecode(data: Uint8Array): Uint8Array {
  if (data.length === 0) throw new WireError("empty COBS frame");
  const out: number[] = [];
  let index = 0;
  while (index < data.length) {
    const code = data[index++];
    const end = index + code - 1;
    if (code === 0 || end > data.length) throw new WireError("malformed COBS frame");
    while (index < end) out.push(data[index++]);
    if (code !== 0xff && index < data.length) out.push(0);
  }
  return Uint8Array.from(out);
}

function validNode(id: number): boolean {
  return Object.values(NODES).includes(id) || (id >= 16 && id <= 31);
}

function validate(packet: Packet): void {
  if (packet.version !== PROTOCOL_VERSION) throw new WireError("unsupported protocol version");
  if (!Number.isInteger(packet.messageType) || packet.messageType < 0 || packet.messageType > 0xff) {
    throw new WireError("message type must fit u8");
  }
  if (!Number.isInteger(packet.flags) || packet.flags < 0 || (packet.flags & ~1) !== 0) {
    throw new WireError("unsupported header flags");
  }
  if (!validNode(packet.src) || !validNode(packet.dst)) throw new WireError("invalid node id");
  if (!u32(packet.bootId) || packet.bootId === 0 || !u32(packet.seq) || packet.seq === 0) {
    throw new WireError("bootId and seq must be nonzero u32 values");
  }
  if (!u32(packet.refBootId ?? 0) || !u32(packet.refSeq ?? 0)) throw new WireError("reference field out of range");
  if (packet.payload.length > MAX_PAYLOAD_BYTES) throw new WireError("payload exceeds protocol maximum");
  const messageName = Object.entries(MESSAGES).find(([, value]) => value === packet.messageType)?.[0];
  if (messageName !== undefined && packet.payload.length !== PAYLOAD_BYTES[messageName as keyof typeof PAYLOAD_BYTES]) {
    throw new WireError("payload length does not match message contract");
  }
}

export function encodePacket(packet: Packet): Uint8Array {
  validate(packet);
  const out = new Uint8Array(HEADER_BYTES + packet.payload.length + CRC_BYTES);
  out[0] = packet.version;
  out[1] = packet.messageType;
  out[2] = packet.flags;
  out[3] = packet.src;
  out[4] = packet.dst;
  out[5] = 0;
  const view = new DataView(out.buffer);
  view.setUint16(6, packet.payload.length, true);
  view.setUint32(8, packet.bootId, true);
  view.setUint32(12, packet.seq, true);
  view.setUint32(16, packet.refBootId ?? 0, true);
  view.setUint32(20, packet.refSeq ?? 0, true);
  out.set(packet.payload, HEADER_BYTES);
  view.setUint16(out.length - CRC_BYTES, crc16CcittFalse(out.subarray(0, out.length - CRC_BYTES)), true);
  return out;
}

export function decodePacket(data: Uint8Array): Packet {
  if (data.length < HEADER_BYTES + CRC_BYTES || data.length > MAX_PACKET_BYTES) {
    throw new WireError("packet length out of range");
  }
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  const payloadLength = view.getUint16(6, true);
  if (payloadLength > MAX_PAYLOAD_BYTES || data.length !== HEADER_BYTES + payloadLength + CRC_BYTES) {
    throw new WireError("declared payload length mismatch");
  }
  if (data[5] !== 0) throw new WireError("reserved header byte must be zero");
  if (crc16CcittFalse(data.subarray(0, data.length - CRC_BYTES)) !== view.getUint16(data.length - CRC_BYTES, true)) {
    throw new WireError("CRC mismatch");
  }
  const packet: Packet = {
    version: data[0], messageType: data[1], flags: data[2], src: data[3], dst: data[4],
    bootId: view.getUint32(8, true), seq: view.getUint32(12, true),
    refBootId: view.getUint32(16, true), refSeq: view.getUint32(20, true),
    payload: data.slice(HEADER_BYTES, data.length - CRC_BYTES),
  };
  validate(packet);
  return packet;
}

export function encodeUart(packet: Packet): Uint8Array {
  const cobs = cobsEncode(encodePacket(packet));
  const frame = new Uint8Array(cobs.length + 1);
  frame.set(cobs);
  return frame;
}

export function decodeUart(frame: Uint8Array): Packet {
  if (frame.length === 0 || frame[frame.length - 1] !== 0 || frame.subarray(0, -1).includes(0)) {
    throw new WireError("UART frame must have one trailing zero delimiter");
  }
  return decodePacket(cobsDecode(frame.subarray(0, frame.length - 1)));
}
