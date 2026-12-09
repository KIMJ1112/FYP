# 2026-12-09_001 嵌入式系统开发报告

## 本次目标与开发前状态

开始 Smart Studio Guardian V2.4 Rev.1.0 的嵌入式实施。工作区只有项目说明、硬件接口表、协议样例和机械参数，没有固件代码、构建工程、Git 元数据、项目状态页或下一任务页。未发现真实串口调试器、开发板或传感器设备。

## 已核对的工程基线

- STM32 主控为 NUCLEO-F411RE，承担本地采样、控制、保护、规则和节点状态；Bridge 不拥有继电器控制权。
- GPIO 与负载链路采用 `hardware/pinmap.csv`、`hardware/headers.csv` 和 `hardware/net_connections.csv`。Relay MCU 输出为 active HIGH，硬件 NPN 将模块输入拉低以吸合，输出 LOW 为复位安全状态。
- CAM 的摄像头数据与 SCCB GPIO 对应 pinmap；运行时 Flash/PSRAM、PWDN/RESET、摄像头方向及 PIR 逻辑电平仍需实测。
- TFT 模块手册给出 240×320、8 针 SPI 接口和背光最大 120mA；该上限不是实际背光电流。模块输入轨和实际屏控制器仍需硬件验证。
- `references/原理图.docx` 将 EC11 被动网络的电源画成 5V；Rev.1.0 net matrix 连接到 MCU 的 3.3V 设计。以当前选择为准并由 ADR 记录差异，固件不驱动供电脚。
- Four `protocol/golden_vectors.json` vectors independently match packet lengths, payload lengths, CRC-16/CCITT-FALSE, and COBS framing. This confirms the existing examples; it does not test new firmware code.

## FreeRTOS、驱动与执行流程

本轮锁定 NUCLEO-F411RE 的 HAL + 原生 FreeRTOS 路线，使用 FreeRTOS Kernel 的 GCC ARM_CM4F port。`ControlTask` 是唯一继电器写入者；SensorTask、SafetyTask 和通信任务按职责划分。此时只有 HAL 启动与任务骨架，传感器总线初始化和设备驱动尚未实现；后续传感器驱动工作单独记录。

Hardware-specific numeric limits remain TBD. The firmware must not convert an unavailable INA219/DS18B20 sample into zero or report an unmeasured protection threshold as calibrated. Reset initializes relay outputs LOW; an ON request is rejected until the required feedback/configuration quality is available.

## 代码与数据结构

The shared wire packet remains byte-serialized from `protocol/wire_contract.json`: 24-byte little-endian header, payload up to 224 bytes, and 2-byte CRC. The serialized packet is never a compiler-layout C struct. The camera image path is independent HTTPS; JPEG is not routed over STM32 UART.

The initial implementation adds versioned build configuration, generated protocol constants/layout, C/Python/TypeScript codecs, four PlatformIO project roots, host tests, and an STM32 FreeRTOS/Cube HAL project. Module call relationships and exact functions are documented in each firmware README as code is added.

## Build, test, memory and flash results

| Command / measurement | Result |
|---|---|
| `python --version` | Python 3.13.5 |
| `.tools/pio-venv/Scripts/pio.exe --version` | PlatformIO Core 6.1.19 |
| `pio device list` | COM3/COM4 are Bluetooth serial ports; no ST-LINK or project USB-UART enumerated |
| Existing protocol vector audit | PASS for 4 vectors (CRC, COBS, payload, declared packet length) |
| Four PlatformIO firmware builds | NOT_RUN until source scaffolding is completed in this report |
| C/Python/TypeScript automated tests | NOT_RUN until source scaffolding is completed in this report |
| Physical tests, RAM/Flash runtime, power, sensor calibration | NOT_RUN; no hardware attached |

Flash/RAM and runtime stack measurements must come from actual compiler and target instrumentation. No numeric resource or experiment results are inferred from design estimates.

## Problems and decisions

1. No Git repository exists in the workspace despite the project instruction to use an existing repository. Local Git initialization will be recorded if performed; no remote is present unless discovered before commit.
2. `docs/PROJECT_STATUS.md` and `docs/NEXT_TASKS.md` were named in the task but missing from disk. Both are now added as live status documents.
3. EC11 source drawing conflicts with the current 3.3V board interface. Recorded in ADR 0001; no firmware behavior depends on KEY.
4. Some physical board values are deliberately null. No CAM memory, mounting-hole coordinate, connector model, or measured relay threshold was fabricated.

## Wiring and flashing

No physical wiring, USB connection, or flashing was performed. Any future steps must first confirm board revision, relay LOW-trigger interface, GPIO electrical levels, and the NUCLEO power path. Use current-limited 5V SELV supplies; keep mains disconnected. Software build success alone does not authorize energizing the system.

## Remaining work and next task

Finish the protocol codec and host tests first, then build the four firmware environments. After target builds, implement and test the STM32 drivers/control/FreeRTOS paths and ESP-IDF Bridge, Entrance, and Console behavior. Hardware tests remain separately NOT_RUN until the user's boards and test equipment are available. The GitHub remote/sync state must be reported separately from any local commit.
