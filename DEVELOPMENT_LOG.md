# Development log
## 2026-12-09 — Rev.1.0 设计基线
完成文档编制与接口映射、初始协议合同及示例向量。未生成生产PCB、STL、四固件或云部署实现；未进行实物测量、构建或云上线。下一步按 CODEX_START.md 建仓并执行。

## 2026-12-09 — 嵌入式工程首轮
开始将文档基线落为固件与协议代码。初始检查发现工作区没有 `.git`、`firmware/`、PlatformIO CLI、STM32/ESP-IDF 工程或状态页；已将这些情况写入 `docs/PROJECT_STATUS.md` 和 ADR。逐条读取 docs、硬件 CSV、机械参数、协议与验收文件，并核对 S3、CAM、TFT 原始图纸。EC11 附件原理图的 5V 供电与 Rev.1.0 3.3V 接口冲突，按当前接口保留并记录，不改成 5V。

工具版本：Python 3.13.5；隔离 PlatformIO Core 6.1.19；`ststm32@19.5.0`、`espressif32@6.7.0`；STM32CubeF4 1.28.1、ESP-IDF 5.2.1 包线；FreeRTOS V11.1.0 上游提交 `dbf70559b27d39c1fdb68dfb9a32140b6a6777a0`。实际固件构建、测试和硬件验收状态见 `docs/devlog/2026-12-09_001_embedded_development.md`；未运行的项目保持 NOT_RUN。

## 2026-12-09 — 四固件构建与嵌入式首轮实现
修复 Hub 的 HAL TIM5 句柄、M4F hard-float 构建参数、HAL APB1 时钟计算，以及 SafetyTask/ControlTask 状态所有权；增加控制状态机 C 主机测试。新增 Bridge 加密 peer allowlist、UART/ESP-NOW/MQTTS 有界路由和有限重试；新增 Entrance 门磁/PIR、摄像抓拍 HTTPS 代码路径；新增 Console ST7789 UI、EC11/按键、SET_CHANNEL/ACK_ALARM 请求及 RMT 灯带。CAM 默认因 PSRAM 和 PWDN/RESET 未验证而禁用。

四套 PlatformIO 固件构建通过。协议生成检查、Python 7 项、C wire codec 和 C control state-machine 测试通过；TypeScript 未运行。详细命令、RAM/Flash linker 输出与限制见 `tests/evidence/2026-12-09_firmware_builds.md` 和 `tests/evidence/2026-12-09_host_tests.md`。新增 `docs/toolchain-lock.md` 实际编译版本、项目状态/下一任务、模块 README 和 `docs/devlog/2026-12-09_002_embedded_development.md`。物理系统验收全部仍为 NOT_RUN，尚未接线、烧录或上电。

## 2026-12-09 — Hub 传感器驱动与解码测试
新增 HAL I2C1、ADC1、DS18B20 1-Wire 采样路径及可移植 SHT31/INA219/MQ-2/DS18B20 解码器；SensorTask 调度 100ms/200ms/1s 采样周期。INA219 与 MQ-2 输出保持未标定状态，MQ-2 warm-up 明确未配置，不生成 ppm。SafetyTask 事件从可能溢出的队列改为按通道合并的锁存掩码并通知 ControlTask。四固件重新构建通过；协议、控制和新增传感器主机测试均通过。硬件总线、量程、时序、校准和中断延迟仍未实测，见 `docs/devlog/2026-12-09_003_embedded_development.md` 和 `tests/evidence/2026-12-09_sensor_driver_host_tests.md`。

## 2026-12-09 — Hub/Bridge UART framing 与 DMA
Hub USART1 增加 circular RX DMA、idle/half/full事件、有限 stream buffer、FreeRTOS LinkTask通知和队列化 TX DMA。共享 COBS帧解析器加入Hub与Bridge、主机测试覆盖分片/粘连/损坏/超长/重同步；Bridge UART方向按pinmap设为RX GPIO4/TX GPIO5。Hub当前仅对帧做协议校验和计数；命令路由/结果返回还未接入，且遵循ADR 0002，不生成未有session ID的Hub上行包。四固件重建、Host stream测试通过；物理UART波形、DMA恢复和端到端消息仍NOT_RUN。见 `docs/devlog/2026-12-09_004_embedded_development.md`。

## 2026-12-09 — FastAPI/SQLite云端API基础
新增有Argon2id密码哈希、HttpOnly会话cookie/CSRF、哈希设备令牌、遥测去重、状态新鲜度、事件和私有JPEG处理、控制请求校验/审计以及有限规则草案的FastAPI API；添加可选MQTTS适配器和Docker/Mosquitto/Caddy配置框架。Python host API测试5项通过，compileall通过。paho-mqtt没有安装，未连接Broker；Docker、Web前端、生产账户/证书与部署均未验证。见 `docs/devlog/2026-12-09_005_cloud_api_development.md` 和 `tests/evidence/2026-12-09_backend_host_tests.md`。
