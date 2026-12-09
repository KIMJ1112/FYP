# 固件工程与 FreeRTOS
## 构建基线
每个固件独立 platformio.ini。STM32: platform=ststm32, board=nucleo_f411re, framework=stm32cube, upload_protocol=stlink, debug_tool=stlink, monitor_speed=115200。ESP: platform=espressif32, framework=espidf，基于 esp32-s3-devkitc-1 创建板级 JSON；普通S3 N16R8配置16MB Flash和Octal PSRAM，实际读flash容量/PSRAM后启用。CAM创建独立配置，未知内存不启用PSRAM假设；检测成功后允许QVGA/VGA等配置，缺PSRAM时使用低分辨率JPEG与单帧缓冲。使用 esp32-camera 组件并锁版本；普通S3用esp_lcd ST7789、RMT/led_strip组件。先测试实际 PlatformIO 支持的 ESP-IDF 版本与组件兼容性，再写锁定版本；不要硬编码不存在的板ID、串口COM号。`pio device list` 识别ST-LINK、CH343P、CH340，记录到本地配置不提交。USB CDC/JTAG与UART0日志不占业务UART。
STM32使用HAL生成初始化、Cortex-M4F FreeRTOS port、heap_4、独立 FreeRTOSConfig.h；实际系统时钟以CubeMX/板卡晶振配置为准，优先HSI PLL 84MHz候选（核对供电/Flash等待周期/APB分频）。HAL时间基准用独立TIM（TIM6并非F411可用，不要套其他芯片；选择未占用TIM如TIM5并验证），SysTick供RTOS，SVC/PendSV/SysTick唯一入口。配置1kHz tick、抢占；NVIC 4位优先级按实际芯片核验，max syscall priority候选5，使用FromISR的中断数值≥5。USART1 RX DMA circular+IDLE/半满/满事件，TX队列/DMA，检查DMA stream/channel不冲突；I2C初期阻塞带有限超时，仅SensorTask拥有；ADC DMA可选，避免重复ISR。Watchdog独立时钟按最坏频率估算窗口，健康检查通过才喂狗。
## STM32模块
`bsp/` pin, clock, uart, i2c, adc, gpio, watchdog；`drivers/` sht31, ina219, ds18b20, mq2, relay, buzzer；`services/` sample_store, node_registry, event_bus, fusion, rules, command, state_store, protocol, config_store；`app/` tasks, boot, diagnostics。模块不互相直接写全局状态；采用固定内存、有界队列、复制快照和简洁接口。避免动态内存热路径；配置Flash区域须从链接脚本划定，不得覆盖程序，双槽CRC/版本及擦写寿命评估，未实现时明确配置非持久化。
| 任务 | 优先级(0最低) | 周期/触发 | 初始栈（字，32bit） | 工作 |
|---|---:|---|---:|---|
| SafetyTask | 5 | 20ms | 384 | 判断最新数据和锁定，优先通知Control |
| ControlTask | 4 | 通知+20ms | 512 | 唯一继电器GPIO写入者，命令/反馈状态机 |
| SensorTask | 3 | INA每100ms、MQ2 200ms、温湿度1s | 768 | I2C/ADC/1-wire采样，发布质量 |
| LinkTask | 3 | DMA事件 | 768 | UART解析、ACK、分发、节点状态 |
| EventTask | 2 | 队列/100ms | 768 | 融合、规则、事件和快照，危险锁定由Safety处理 |
| HealthTask | 2 | 500ms | 384 | 健康、心跳、喂狗、资源统计 |
| LogTask | 1 | 队列 | 384 | VCP限速日志 |
以上是初始参数，不是实测任务性能。Control优先取锁定通知并在输出前再次检查原子安全锁，普通队列满不能阻断保护（直接通知+锁标志）。继电器初始GPIO设LOW再切输出；未初始化/校准无效禁止对应ON。消息队列建议cmd16、event32、UART RX ring1024、TX8；事件溢出计数并状态重同步，遥测合并，报警/最终结果优先。记录 stack high water mark、heap最小余量、任务执行和超时；Release栈裕量目标≥25%。日志不在高优先级同步阻塞；ISR只收数据/通知并按需yield。
SensorTask用vTaskDelayUntil/截止时间调度；DS18B20启动转换后返回，在约750ms（12bit）后读scratchpad+CRC，不能忙等750ms；1-Wire微秒时序用定时器或短临界段且量化影响。SHT31非阻塞单次测量+CRC；INA219周期采样校准并保留bus/shunt/current/quality，积分使用单调时间（有间断不插值）；MQ2原始ADC、mV、相对基线、warmup质量。驱动有错误状态而非虚构0。
## Bridge S3
ESP-IDF任务：UART_rx/parser、router、espnow_rx/tx、mqtt_client、health/provision、outbox。Wi-Fi callback只把小帧拷入队列；不调用阻塞网络或UART发送。两个方向独立可靠队列，传输ACK与业务结果分离；消息校验并保持origin。缓存优先事件/结果，遥测最后值，队列上限128事件候选；重连只补传历史数据（标时间/延迟），不能回放控制。Bridge重启清理请求队列，向STM32请求新快照。桥不直接修改STM32配置或输出。
## Entrance CAM
Door/PIR任务：10ms采样、30ms稳定消抖，两个非法组合稳定500ms上报故障；PIR上电60s初始预热并以实际模块为准，保留hold和有效性。立即上报变化，1s heartbeat含原始位、派生状态、PIR、boot_id/seq、质量；不要将长HIGH解释为多个人。Camera任务独立队列深度2，event_id去重，使用esp_camera初始化，XCLK先20MHz候选按板/传感器核验；低分辨率JPEG、单fb初始，抓拍后尽快返回frame buffer；HTTPS上传与采样任务隔离，限制图片大小/重试；有PSRAM验证后可提高分辨率。断网存一到数张有界JPEG（按真实内存），可选microSD持久化，先验证卡接口、容量和保留策略；不阻塞传感器。错误上报capture_failed，不替代报警。
## Console S3
InputTask 10ms采样、EC11正交解码/PCNT，DisplayTask刷新变化区域，LightTask 25~50Hz输出RMT，LinkTask ESP-NOW，HealthTask；输入请求显式ID、等待final，不直接改变reported。状态缓存带age，3秒未更新标STALE，5秒离线（设计值），隐藏旧功率为最新值的错觉。默认灯光30%，LCD背光PWM高有效。S3的任务核亲和性根据ESP-IDF和性能验证决定，不能假定双核是安全冗余。

## Current Hub implementation state
`firmware/guardian_hub/src/hub_sensors.c` owns I2C1, ADC1 and PB5 1-Wire setup. `SensorTask` calls `hub_sensors_step()` every 10ms; the driver schedules INA219 at 100ms, MQ-2 at 200ms, and SHT31/DS18B20 work at 1s intervals. DS18B20 conversion is started and returned from, then read after a 750ms deadline; the SensorTask does not wait for the conversion. Snapshot copies are protected by short FreeRTOS critical sections.

`firmware/guardian_hub/src/hub_link.c` owns USART1 on PA9/PA10 at the contract's 115200 8N1. RX uses DMA2 Stream2 Channel4 circular DMA and a 512-byte buffer; half/full/IDLE callbacks copy new bytes to a bounded 1024-byte stream buffer and notify LinkTask. TX uses DMA2 Stream7 Channel4 with an eight-frame bounded queue. Both DMA and UART IRQs use priority 6, below the FreeRTOS syscall ceiling configured at 5. LinkTask drains at most 256 bytes per step into the shared `sg_uart_stream` parser, which accepts split frames, rejects malformed/oversized packets, and resumes at the next zero delimiter. RX frames are validated and counted; application routing, command execution, response packets, and the packet TX producer are not connected yet. The TX API requires a caller-supplied contract packet with a valid Hub session ID.

The SHT31 uses a single-shot command and CRC-8 validation. Each INA219 is configured with `0x299F` for the design candidate 32V/+-80mV continuous profile, calibration register 4096 and 100uA current LSB; its readings remain `VALID_UNCALIBRATED` until shunt, address and reference-meter calibration are verified. MQ-2 reports raw ADC and provisional pin/sensor millivolts only; warm-up is unconfigured and no ppm is calculated. DS18B20 scratchpad CRC and range are checked. Peripheral failures update quality and timestamp instead of substituting a zero measurement.

The PB5 bit-bang 1-Wire reset masks interrupts for about 550us and each data slot for about 65us by design. Those durations have not been measured on hardware and must be checked against SafetyTask and UART latency before release. No sensor path currently authorizes relay ON or applies an unmeasured protection threshold. The shared UART stream parser has host tests for fragmented/concatenated frames, bad COBS/CRC, oversized input, and resynchronization. Hub USART DMA waveform, overrun recovery, bridge wiring, and end-to-end commands remain `NOT_RUN`.
