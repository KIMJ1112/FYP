# Firmware build evidence — 2026-12-09

All builds used PlatformIO Core 6.1.19. The STM32 environment resolved GNU Arm Embedded 12.3.1, STM32CubeF4 1.28.1, FreeRTOS Kernel V11.1.0 (commit `dbf70559b27d39c1fdb68dfb9a32140b6a6777a0`). The three ESP-IDF environments resolved ESP-IDF 5.2.1, Xtensa GNU 13.2.0, and esptool 4.5.1. Entrance CAM resolved `espressif/esp32-camera` exactly 2.0.10, recorded in `firmware/entrance_cam/dependencies.lock`.

| Command | Result | RAM (linker) | Flash (linker) |
|---|---|---:|---:|
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/guardian_hub` | PASS | 26,876 / 131,072 B | 25,844 / 524,288 B |
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/bridge_s3` | PASS | 33,100 / 327,680 B | 791,781 / 1,048,576 B |
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/entrance_cam` | PASS | 33,048 / 327,680 B | 773,757 / 1,048,576 B |
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/guardian_console` | PASS | 33,648 / 327,680 B | 831,957 / 1,048,576 B |

The S3 values are image-linker limits under the repository's 2 MB build/partition profile. They do not establish the Flash fitted to any physical S3 module. No image was uploaded and no board was powered. Entrance camera initialization is intentionally disabled unless the actual PSRAM mode and CAM PWDN/RESET wiring are verified and provisioned.

The STM32 build initially exposed a missing Cortex-M4F float ABI at compile/link and an unavailable HAL prescaler macro. The project now explicitly uses `fpv4-sp-d16`/hard float and derives the APB1 timer clock by comparing PCLK1 with HCLK. All four builds passed again after Hub sensor/UART and Bridge parser integration on 2026-12-09.
