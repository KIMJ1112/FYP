# Embedded toolchain lock

| Component | Locked selection | Verification |
|---|---|---|
| Host Python | 3.13.5 | `python --version`; ESP-IDF environment reports the same version |
| PlatformIO Core | 6.1.19 | `.tools/pio-venv/Scripts/pio.exe --version` |
| STM32 platform | `ststm32@19.5.0` | Hub build output |
| STM32 framework | `framework-stm32cubef4@1.28.1` | Hub build output |
| ARM GNU compiler | 12.3.1 | Hub build output; Cortex-M4F hard-float |
| FreeRTOS Kernel | V11.1.0, commit `dbf70559b27d39c1fdb68dfb9a32140b6a6777a0` | Git submodule; GCC `ARM_CM4F` port |
| ESP32 platform | `espressif32@6.7.0` | All three S3 build outputs |
| ESP-IDF | `framework-espidf@3.50201.240515` (5.2.1) | All three S3 build outputs |
| Xtensa GNU compiler | `toolchain-xtensa-esp-elf@13.2.0+20230928` (GNU 13.2.0) | All three S3 build outputs |
| ESP-IDF component manager | 1.5.3 | Installed in PlatformIO ESP-IDF Python environment |
| ESP32 camera component | `espressif/esp32-camera` 2.0.10 | Exact manifest pin and `firmware/entrance_cam/dependencies.lock` hash |
| PlatformIO esptool | `tool-esptoolpy@1.40501.0` (4.5.1) | S3 build outputs |
| Node.js / TypeScript runner | NOT_INSTALLED | No Node executable was found; TypeScript codec execution is NOT_RUN |
| FastAPI | 0.128.0 | `backend/requirements.txt`; host tests on Python 3.13.5 |
| SQLAlchemy | 2.0.39 | `backend/requirements.txt`; SQLite API tests pass |
| Pydantic | 2.10.3 | `backend/requirements.txt`; API validation tests pass |
| Uvicorn | 0.40.0 | `backend/requirements.txt`; server launch NOT_RUN |
| argon2-cffi | 21.3.0 | `backend/requirements.txt`; login tests pass |
| paho-mqtt | 2.1.0 | `backend/requirements.txt`; not installed locally; TLS broker integration NOT_RUN |
| Docker / Compose | NOT_INSTALLED | Deployment scaffold not built or started |

## S3 build profile

`firmware/common/boards/sg_s3_detect.json` selects a 2 MB maximum firmware image/partition layout, 40 MHz flash clock, and DIO build mode so the projects can be compiled reproducibly without a connected board. These are software build settings, not observations of the installed module. Actual Flash size, PSRAM presence and mode, CAM PWDN/RESET, and peripheral electrical behavior remain TBD. Do not flash the generated image until the module capacity and board profile are confirmed.

## Build results

All four PlatformIO build commands passed on 2026-12-09. Full command and linker size outputs are recorded in `tests/evidence/2026-12-09_firmware_builds.md`. The Entrance image includes the exact camera component lock, but camera initialization is disabled in the default unverified PSRAM/PWDN/RESET profile.
