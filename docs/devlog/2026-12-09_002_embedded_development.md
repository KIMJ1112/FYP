# 2026-12-09_002 嵌入式系统开发报告

## 本次目标与开发前状态

本轮从首轮固件引导继续，目标是修正 STM32 构建与任务同步问题，补上 Bridge、Entrance 和 Console 固件入口，运行四套目标构建及协议/控制主机测试，并登记可复查的构建证据。开始时仓库已有协议编解码器、初始 STM32/Bridge 源码和工具链选择；三套 ESP32-S3 工程与 STM32 安全任务仍不完整，且没有板卡、传感器或 ST-LINK 可做实物测试。

## 工程组织与权威边界

NUCLEO-F411RE 仍是唯一继电器控制权威。Bridge 负责在 UART、授权 ESP-NOW peer 和 MQTTS 之间转发协议帧；Entrance 采集门磁/PIR、响应抓拍请求；Console 显示快照并发送待确认控制请求。JPEG 走独立 HTTPS 路径，不走 STM32 UART。

```mermaid
flowchart LR
    E[Entrance: door / PIR / capture] <-->|Encrypted ESP-NOW ch 6| B[Bridge]
    C[Console: UI / requests] <-->|Encrypted ESP-NOW ch 6| B
    B <-->|UART 115200 8N1, COBS, CRC| H[STM32 Hub: local authority]
    B <-->|MQTTS, bounded queues| W[Cloud]
    E -->|HTTPS JPEG + event ID| W
    H -->|ControlTask only| R[CH1 / CH2 relays]
```

所有设备的继电器上电 GPIO 仍为 LOW。INA219 校准参数没有测量值，因此 `sg_control` 默认拒绝 ON；安全事件由高优先级 SafetyTask 送往 ControlTask，避免两个任务并发修改控制状态或绕过单一继电器写入入口。

## STM32 HAL 与 FreeRTOS

`main.c` 先初始化时钟和安全 GPIO，再创建队列/任务并启动调度器。HAL tick 使用 TIM5，SysTick 留给已锁定的 GCC `ARM_CM4F` FreeRTOS port。TIM5 句柄由中断入口和时基实现共同引用，改为外部链接；启动代码显式包含 FreeRTOS 调度器声明。

主要任务：

- `SafetyTask` 阻塞等待有界安全事件队列；收到事件后设置通道故障位并通知 ControlTask。
- `ControlTask` 独占共享控制状态与继电器 GPIO；先处理安全位，再处理普通请求并检查 TTL、通道号和预期状态版本。
- `SensorTask`、`LinkTask`、`HealthTask` 保留真实任务边界。传感器驱动和 UART DMA 当前尚未接入；不会以循环计数或假值冒充传感读数。
- `HealthTask` 周期读取各任务栈高水位，实际运行数据需等接板后采集。

FreeRTOS 原生队列、任务通知、延时和调度器均参与固件构建。共享控制状态机增加主机测试，覆盖未标定拒绝、错误限制、过期 TTL、版本不匹配、反馈 pending/执行、故障锁定和授权解锁时长。

## Bridge 与协议路由

Bridge 使用 ESP-IDF UART 驱动处理 GPIO4/5、115200 8N1。接收路径先做 COBS 解码，再以共享 C 编解码器校验长度、协议版本、消息类型、节点 ID 和 CRC。三个有界队列分别缓存发往 Hub 的帧、发往 ESP-NOW 节点的帧、等待 MQTTS 发布的帧。MQTTS 使用 ESP-IDF 根证书 bundle；下行主题 `ssg/v1/down`，上行主题 `ssg/v1/up`，消息体是共享二进制 wire packet。

入口和 Console 节点只有在本地 provisioning 文件提供 MAC 和非零 LMK 后才加入 ESP-NOW 加密单播 peer 表。射频信道固定为 6；Bridge 检查 Wi-Fi AP 信道，不一致时拒绝联网。无线链路最多尝试三次，链路层 send success 不被解释为应用执行成功。

`firmware/bridge_s3/provision.example.h`、`firmware/entrance_cam/provision.example.h` 和 `firmware/guardian_console/provision.example.h` 只有空凭据和零值占位。真实映射与密钥仍由本地 ignored 文件提供，没有提交。

## Entrance Node

Entrance 对 GPIO14/21 门磁输入做 50 ms 消抖；持续 500 ms 的双高/双低才判为线路故障。GPIO1 PIR 在软件配置的 60 秒 warm-up 窗口内标记 `WARMUP`。ESP-NOW 事件帧用固定 9 字节布局，遵循共享协议生成的尺寸常量。

抓拍请求进入容量为 2 的 FreeRTOS 队列。摄像任务通过 `esp32-camera` 2.0.10 获取单张 QVGA JPEG，并用 HTTPS POST、TLS 根证书、Bearer token、事件 ID 和 8 秒超时上传；最多三次尝试。摄像头初始化在默认 profile 被显式关闭，因为实际 PSRAM mode/容量及 PWDN/RESET GPIO 未验证。只有确认这些值并配置本地 profile 后才能启用。当前镜像能编译这条代码路径，但未接摄像头或上传服务。

## Guardian Console

Console 采用 ESP-IDF 的 ST7789 panel 驱动，SPI 初始时钟 1 MHz；屏幕显示总览、环境、门磁/PIR、两个通道与 Bridge 在线状态。GPIO15/16 是通道请求键；命令使用协议中的 `SET_CHANNEL`、状态版本和 1000 ms TTL。请求实际发送后显示 pending，收到快照/执行结果才更新目标状态。

GPIO4/5 以四相采样驱动 EC11 页面翻转；ACK GPIO17 短按发送 `ACK_ALARM`，长按进入设置页。GPIO18 通过 RMT 发送 24 灯、四区各 6 灯的低亮度效果；灯光任务非阻塞主输入和协议处理。显示颜色、安装方向、背光限流与 EC11 方向仍需屏幕和机械件实测。

## 构建与测试结果

工具链实际输出为 PlatformIO Core 6.1.19、STM32 GNU 12.3.1、ESP-IDF 5.2.1、Xtensa GNU 13.2.0、esptool 4.5.1；FreeRTOS V11.1.0 子模块提交和 Camera 2.0.10 lock 见 `docs/toolchain-lock.md`。四固件构建通过，精确命令和链接内存输出见 `tests/evidence/2026-12-09_firmware_builds.md`。

| 固件 | Build | RAM | Flash |
|---|---|---:|---:|
| Guardian Hub | PASS | 25,248 / 131,072 B | 11,676 / 524,288 B |
| Bridge S3 | PASS | 33,100 / 327,680 B | 791,717 / 1,048,576 B |
| Entrance CAM | PASS | 33,048 / 327,680 B | 773,757 / 1,048,576 B |
| Guardian Console | PASS | 33,648 / 327,680 B | 831,957 / 1,048,576 B |

注意：S3 工程使用 2 MB build/partition ceiling；1 MB 是当前 app 分区链接上限，均不是模块实测容量。

协议生成检查通过；Python wire 测试 7 项通过；C wire codec 和 C control state machine 测试通过。Node.js 不可用，TypeScript codec 执行状态为 `NOT_RUN`。Acceptance T27 因此登记 `PARTIAL`，T30 四套构建登记 `PASS`。

## 遇到的问题与修复

1. 首次 Hub 编译中 FreeRTOS CM4F port 缺少 FPU 指令目标参数；为编译和链接同时添加 Cortex-M4F hard-float 参数。
2. HAL 时钟宏在锁定 HAL 包中不可用；以 PCLK1/HCLK 比较得出 APB1 timer clock 是否需倍频。
3. SafetyTask 曾并发修改状态机，并按名称查找任务但未启用 FreeRTOS 配置；改成有界事件队列和创建时保存的任务句柄。状态机仍只由 ControlTask 调用。
4. IDF 包在无版本提交的本地仓库中尝试读取 Git 描述；为每套 ESP-IDF 项目添加静态 `version.txt`。
5. PlatformIO 的 S3 board descriptor 需要具体分区/镜像尺寸、flash mode 和频率才能生成分区镜像。选择 2 MB 软件 build ceiling、DIO、40 MHz 以完成可重复构建；该值未用作板卡容量声明或烧录依据。
6. 默认未启用外部 PSRAM时，ESP-IDF 的 PSRAM 检测 API 不会链接；将摄像头检测/初始化放在 verified PSRAM Kconfig 条件中，默认明确禁用。

Hub 构建仍有 newlib 未实现 `_read`/`_write` 等系统调用及 ELF RWX segment warning；当前固件未调用标准输入输出，仍需结合最终链接脚本与调试口方案复核。

## 实际接线、烧录和验收

没有执行接线、烧录、上电或云服务操作。Hub继电器保护阈值未标定；CAM没有启动摄像头；ESP-NOW/MQTTS/TLS 仅做编译验证；TFT和RMT未观察物理效果。所有物理验收行仍 `NOT_RUN`。

## 下一步

先实现并测试 Hub 传感器驱动和 UART DMA 帧收发，再完成命令/快照/事件的端到端映射。随后添加有界规则引擎、节点管理、门磁/PIR时序融合与设备健康算法，且为每个功能同步测试和验收编号。实物测试前先填写测量模板，不启用猜测的保护参数。
