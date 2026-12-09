# 2026-12-09_004 UART DMA and shared framing development

## Goal and starting state

The Bridge already used an ESP-IDF UART task, but its COBS framing parser was private to `main.c`; the Hub LinkTask was idle. The Bridge UART GPIO constants also disagreed with the authoritative pinmap directions. This work adds a shared host-tested frame parser, moves Bridge parsing onto it, and gives the Hub a bounded USART1 DMA transport.

## UART and DMA path

The Hub uses USART1 at 115200 baud, 8 data bits, no parity, one stop bit. PA9 is TX and PA10 is RX, AF7, matching the pinmap. RX is DMA2 Stream2 Channel4 in circular mode with a 512-byte DMA buffer. Half-transfer, full-transfer and UART IDLE events copy only the new span into a 1024-byte FreeRTOS stream buffer, then notify LinkTask. The DMA callback computes wrap from the HAL event position. If the stream buffer cannot accept the entire span, it records overflow, resets the partial parser state in LinkTask, and waits for the next zero delimiter before accepting another frame.

LinkTask processes at most 256 input bytes each pass. If more remain, it notifies itself rather than blocking. The shared parser keeps a bounded COBS frame buffer and calls the generated packet decoder only at delimiters. It counts valid, malformed and oversized frames. Invalid framing never reaches a product callback.

TX has an eight-entry fixed-size queue. `hub_link_send_packet()` validates a raw contract packet, COBS-encodes it with a zero delimiter, and copies the frame into the queue. DMA2 Stream7 Channel4 sends one frame at a time from static storage; completion wakes LinkTask to start the next frame. The queue API compiles but has no application producer yet.

Interrupt priority is 6 for USART1 and its DMA streams. `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` is 5, so these ISRs may call the FreeRTOS FromISR stream-buffer/notification APIs. This priority ordering and the actual DMA event/wire timing remain unmeasured on a physical board.

## Shared parser and Bridge changes

`sg_uart_stream_feed()` accepts arbitrary byte chunks, so callers can pass partial or concatenated reads. It bounds the COBS buffer to the maximum contract packet plus framing overhead, rejects malformed packet length/version/CRC/fields through `sg_packet_decode()`, discards an oversized frame until the next zero delimiter, and then resumes. The callback is synchronous; its payload pointer is valid only during that callback.

Bridge `uart_task` now feeds this parser. Valid Hub frames are routed using the original raw packet bytes derived from the payload pointer and contract header length. Bridge UART RX/TX pins are GPIO4/GPIO5 respectively, matching `hardware/pinmap.csv` and `hardware/headers.csv`.

## Command/session boundary

The Hub presently validates and counts inbound frames; it does not route COMMAND, publish telemetry, or send command results. ADR 0002 records that the contract calls for a fresh Hub boot ID and upstream expiry must be converted into a trustworthy remaining TTL. Until those properties have an implementation and tests, adding a control producer would risk changing a relay without a reliable final result or replay boundary. `hub_link_send_packet()` therefore requires a caller-provided valid packet; it does not invent a session ID. Remote command execution remains unavailable.

## Test coverage

`tests/protocol/test_sg_uart_stream.c` builds as host C11 with warnings as errors. It verifies a frame split between feed calls, multiple concatenated frames, invalid COBS, CRC corruption, oversized discard, and resynchronization. The existing wire and control tests and sensor decoder test also pass. PlatformIO rebuilt all four firmware after the shared parser and Hub UART changes. RAM/Flash values are recorded in `tests/evidence/2026-12-09_firmware_builds.md`.

The exact host test command is:

```powershell
gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/common/protocol/include -Iprotocol/generated tests/protocol/test_sg_uart_stream.c firmware/common/protocol/src/sg_uart_stream.c firmware/common/protocol/src/sg_wire.c -o .tools/test_sg_uart_stream.exe
& .tools/test_sg_uart_stream.exe
```

## Hardware and next work

No UART cable was attached and no firmware was flashed or powered. Before real tests, verify 3.3V common ground and PA9↔Bridge RX GPIO4, PA10↔Bridge TX GPIO5, 115200 8N1, and capture RX/TX with a logic analyzer. Exercise continuous frames while sensor sampling and confirm no DMA overrun or missed FreeRTOS notification. Check reset recovery, missing peer, bad CRC, oversized COBS and queue-full behavior.

Next software steps: choose and implement a boot/session ID source; define where Bridge validates and decrements cloud expiry; then add Hub command ingress/deduplication/results and telemetry producers. Follow with host-paired Bridge/Hub tests. Do not enable remote ON until the session/expiry path and INA calibration gate are both closed.
