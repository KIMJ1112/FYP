# ADR 0001: Embedded bootstrap and interface evidence

- Date: 2026-12-09
- Status: Accepted for implementation baseline; hardware validation remains open

## Context

The workspace contained the V2.4 Rev.1.0 design package but no firmware source, no `.git` directory, no `docs/PROJECT_STATUS.md`, and no `docs/NEXT_TASKS.md`. PlatformIO Core, PlatformIO platforms, compiler packages, and serial devices had not been on the current shell PATH. The selected PCB drawings and measurement matrix explicitly leave some memory, power, and mechanical properties unverified.

## Decisions

1. Keep NUCLEO-F411RE as the only load-control authority. Bridge, Entrance, and Console communicate through the versioned wire contract. No remote acknowledgement is treated as proof that a relay or load changed state.
2. Treat `hardware/pinmap.csv` and `hardware/net_connections.csv` as the firmware GPIO/electrical interface. The relay MCU outputs are active HIGH: the NPN stage pulls the low-trigger relay input LOW. GPIO LOW is the boot-safe de-energized state.
3. Preserve the current Rev.1.0 EC11 interface of 3.3 V, GPIO4/GPIO5 quadrature inputs, and optional unpopulated GPIO6 key. `references/原理图.docx` depicts the passive encoder network connected to 5 V. This conflicts with the current `hardware/net_connections.csv` and the current 3.3 V MCU input design. The firmware does not drive this supply pin; do not wire the module to 5 V unless the hardware owner revises the interface after measurement.
4. Do not enable PSRAM, rely on an installed Flash capacity, or assign a CAM camera PWDN/RESET GPIO until the installed board and schematic are verified. Runtime detection and a no-PSRAM path are required. The S3 build descriptor uses a 2 MB image/partition ceiling so host builds can produce an image; it is not a measurement or authorization to flash. The CAM drawing's module BOM lists an N8 module, while the physical board's actual memory and camera sensor are not confirmed by that BOM.
5. Keep protection thresholds uncalibrated until current/temperature measurements exist. Firmware defaults remain unable to assert `observed=ON` or use unmeasured limits as validated safety limits. Electrical measurement is not fan-speed or illumination feedback.
6. Use PlatformIO Core 6.1.19, PlatformIO `ststm32` 19.5.0 and `espressif32` 6.7.0 as the fixed build baseline because these exact versions are installed and all four project builds pass with them. Pin all framework/toolchain packages used by builds; do not use floating `latest` selectors.
7. Use the upstream FreeRTOS Kernel V11.1.0 source at commit `dbf70559b27d39c1fdb68dfb9a32140b6a6777a0`, with the GCC ARM_CM4F port, instead of the older FreeRTOS copy bundled in STM32CubeF4 1.28.1. This keeps the selected native kernel version explicit while retaining STM32Cube HAL.
8. Keep mock tests host-only and separate from hardware PlatformIO environments. No mock result is reported as a physical measurement.
9. Use ESP-NOW channel 6 for the current Bridge/Entrance/Console firmware baseline; Bridge rejects a Wi-Fi AP on a different channel. The installed router must be configured or measured before network hardware testing.

## Evidence and open measurements

- Four protocol golden vectors pass CRC-16/CCITT-FALSE, COBS, payload, and declared-length checks against `protocol/wire_contract.json`.
- The CAM pin mapping agrees with `hardware/pinmap.csv`; board memory, PWDN/RESET, PIR high level, and physical pin orientation remain `NOT_RUN` in `tests/measurement_template.csv`.
- The TFT module sheet confirms the 1x8 order `GND, VCC, SCL, SDA, RST, DC, CS, BL`, 240x320 panel, 42.72x70.30 mm board envelope, and a 120 mA backlight maximum rating. This is a rating, not measured current.
- Local Python is 3.13.5. Node.js is absent from PATH; TypeScript execution is `NOT_RUN`. PlatformIO Core 6.1.19, ARM GNU 12.3.1, ESP-IDF 5.2.1, Xtensa GNU 13.2.0, and the exact ESP32 camera component lock are recorded in `docs/toolchain-lock.md`.
- No ST-LINK, USB serial adapter, or project device was enumerated. `pio device list` found only Bluetooth COM3/COM4; those are not project programming ports.

## Consequences

Software can proceed with protocol, host-tested logic, and firmware builds. Physical camera operation, relay protection limits, and manufacturing remain blocked by G01-G09 evidence. This ADR records the EC11 source discrepancy without changing the user-selected Rev.1.0 pin/electrical interface.
