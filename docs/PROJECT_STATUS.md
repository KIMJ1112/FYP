# Project status

Updated: 2026-12-09

## Repository and implementation

| Area | State | Evidence |
|---|---|---|
| Design baseline and source data | Reviewed | `docs/00_INDEX.md` through `docs/13_SOURCES.md`, hardware CSVs, mechanical parameters, protocol contract, references, and acceptance matrix reviewed |
| Git | Local-only branch; changes are not synced | `feature/embedded-system`; no configured remote |
| Shared wire protocol | Implemented and host-tested | Generated C/Python/TypeScript contracts; C/Python pass; TypeScript runtime not available |
| Shared control state machine | Implemented and host-tested | Safe uncalibrated startup, expiry/revision checks, feedback phases, fault lock/unlock tests |
| Guardian Hub firmware | Build PASS | PlatformIO + STM32Cube HAL + native FreeRTOS; 26,876 B RAM and 25,844 B Flash on the current build |
| Bridge S3 firmware | Build PASS | UART/ESP-NOW/MQTTS routing, shared COBS/packet validation, static encrypted peer allowlist, bounded queues, and finite retries implemented |
| Entrance CAM firmware | Build PASS | ESP-IDF; door/PIR state path and bounded HTTPS capture worker compile; camera init remains disabled pending verified PSRAM and control pins |
| Guardian Console firmware | Build PASS | ESP-IDF display/input/RMT code implemented; hardware display remains unverified |
| Hub sensor drivers | PARTIAL | HAL I2C/ADC/1-Wire paths and host-tested decoders compile; physical bus/accuracy/timing tests remain NOT_RUN |
| Hub UART DMA | PARTIAL | Circular RX DMA and bounded TX DMA queue build; frame validation works; application routing/response producer and hardware verification remain open |
| Command freshness/session ID gate | OPEN | ADR 0002; local queue TTL exists, but session uniqueness and upstream expiry validation must be resolved before remote ON or control-result reports |
| Local rules, node lifecycle, sensor fusion, equipment health | NOT_IMPLEMENTED | No production module or acceptance evidence yet |
| FastAPI / SQLite API | PARTIAL | Four host tests pass for login/CSRF, device-token telemetry idempotency, state freshness, command gate, and private JPEG access; migrations and site-level authorization remain open |
| MQTT TLS adapter | PARTIAL / NOT_RUN | TLS/QoS1 non-retained publish and result handling implemented; Paho not installed locally, no broker/ACL test performed |
| React / ECharts web app | NOT_IMPLEMENTED | Node/npm unavailable; no UI package exists yet |
| AI rule proposal | PARTIAL | Deterministic validated draft endpoint exists; LLM integration and acceptance evaluation are not implemented |
| Cloud deployment | SCAFFOLD / NOT_RUN | Compose, Mosquitto, and Caddy files exist; Docker unavailable and no certificates, secrets, web bundle, or deployment test exist |
| PCB and mechanical artifacts | DESIGN_INPUTS_ONLY | Connection matrices and parameter sources exist; no native EDA projects or validated production models are claimed |
| Physical system tests | NOT_RUN | No attached project boards, ST-LINK, or supported project serial interface enumerated |
| Cloud deployment / PCB fabrication / CAD fit check | NOT_RUN | No deployment, fabrication, or physical fit check is represented as complete |

## Build baseline

PlatformIO Core 6.1.19, ST platform 19.5.0, STM32CubeF4 1.28.1, ARM GNU 12.3.1, ESP platform 6.7.0, ESP-IDF 5.2.1, Xtensa GNU 13.2.0, and FreeRTOS Kernel V11.1.0 are fixed in `docs/toolchain-lock.md`. The ordinary S3 build descriptor uses a 2 MB image/partition ceiling for reproducible host builds; this is a build limit, not a measurement of installed Flash. Actual Flash, PSRAM, and CAM wiring remain TBD.

## Release statement

The embedded build baseline and cloud API scaffold are in progress; the full product request remains incomplete. Four-firmware integration, React/web implementation, broker deployment, PCB/CAD artifacts, and hardware acceptance have not passed. No real sensor or performance result is claimed. Any `NOT_RUN` acceptance item remains open until measured evidence is added under `tests/evidence/` and its acceptance row is updated.
