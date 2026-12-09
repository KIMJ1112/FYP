# 2026-12-09_003 Hub 传感器驱动开发报告

## 目标与开发前状态

本轮为 Guardian Hub 补上可构建的 HAL 传感器采样路径和可主机测试的解码逻辑，并修正安全事件通知不应因队列满而丢失的问题。开发前 SensorTask 只有周期性空转；I2C、ADC、1-Wire 未初始化。ControlTask 和 SafetyTask 通过事件队列衔接，队列满时无法保证新通道故障一定被记住。INA219 配置候选为 `0x299F`（32V/+-80mV 连续模式），不是实测或最终标定值。

同时将 Bridge 的 UART RX/TX 定义改为 GPIO4/GPIO5，与 `hardware/pinmap.csv` 的方向一致；对应 ESP-IDF Bridge 工程重新构建通过。

已按项目基线使用 `hardware/pinmap.csv`、硬件连接表和 `docs/03_HARDWARE_PCB.md` 中的地址、分压和引脚；这些设计值不会被标记为实测。与传感器及安全状态相关的准确度、阈值和硬件行为都仍需后续测试。

## 实现内容与调用顺序

启动流程为 `main()` → `hub_sensors_init()` → `app_tasks_start()` → scheduler → `SensorTask` 每10ms调用 `hub_sensors_step()`。初始化失败进入现有 `Error_Handler()`；传感器缺席、CRC错误或转换未就绪则写入质量状态，任务继续运行，不用零值伪装测量结果。

`hub_sensors_step()` 内部截止时间调度如下：

| 采样 | 周期/等待 | 接口和实现 |
|---|---:|---|
| INA219 两路 | 100ms | I2C1、7位地址0x40/0x41，有限5ms HAL事务超时 |
| MQ-2 | 200ms | ADC1 channel 0 / PA0，12位，480周期采样 |
| SHT31 | 1s | 0x44 单次高重复性命令；20ms 后读取两组数据和CRC |
| DS18B20 | 1s 启动；转换后750ms读取 | PB5 单总线，Skip ROM、Convert T、Scratchpad和Dallas CRC |

DS18B20转换时间由状态和deadline表示，SensorTask期间继续服务INA219和MQ-2。快照按每个设备分开保存质量、更新时间和字段；`hub_sensors_snapshot_read()` 在短临界区复制，后续LinkTask可读取一致快照。当前尚未连接这个快照到UART协议。

```mermaid
sequenceDiagram
    participant Main
    participant SensorTask
    participant HubSensors
    participant HAL
    participant Devices as I2C/ADC/1-Wire设备
    Main->>HubSensors: hub_sensors_init()
    Main->>SensorTask: 启动调度器
    loop 每10ms
        SensorTask->>HubSensors: hub_sensors_step(now)
        HubSensors->>HAL: 到期的有限超时读/写
        HAL->>Devices: 采样或启动转换
        Devices-->>HAL: 原始字节/ADC码/错误
        HubSensors->>HubSensors: CRC、范围、单位和质量检查
    end
```

## 驱动原理与关键数据

- `sg_sht31_decode()` 检查 Sensirion CRC-8 (`0x31`, init `0xFF`)，再按 SHT31 线性公式输出摄氏度百分之一和相对湿度百分之一。温度超出量程会拒绝。
- `sg_ina219_decode()` 检查 CNVR/OVF 状态，bus 以4mV/count、shunt以10uV/count解码。当前寄存器配置为 `0x299F`（32V/+-80mV 连续模式），用0.1Ω（R100）设计输入、100uA current-LSB候选，CAL为4096、power-LSB为2mW。驱动质量保持 `VALID_UNCALIBRATED`，实际地址焊盘、电阻、校准和参考表测试通过前不能用于保护结论。
- `sg_mq2_scale_adc()` 验证12位ADC输入后，按3300mV参考及10k/15k分压设计值计算引脚和模块端电压。快照同时标记 `warmup_configured=0` 与 `VALID_UNCALIBRATED`；未配置预热、基线和传感器曲线，因此不生成ppm或报警阈值。
- `sg_ds18b20_decode()` 检查Dallas/Maxim CRC-8并验证-55°C到125°C范围，再将有符号1/16°C原始值转换成百分之一摄氏度。
- 质量区分 `NO_SAMPLE`、`VALID`、`VALID_UNCALIBRATED`、`NOT_READY`、`IO_ERROR`、`BUS_ERROR`、`CRC_ERROR` 和 `OUT_OF_RANGE`。无效样本不会被当作零。
- `hub_sensor_snapshot_t` 按两路INA、MQ-2、SHT31、DS18B20分别存储值、单调tick时间和质量。Energy积分、健康判定、保护阈值和网络上报尚未实现。

I2C的GPIO/时钟由 `HAL_I2C_MspInit()` 配置PB8/PB9 AF4开漏，100kHz；外部上拉必须按实物检查。ADC由 `HAL_ADC_MspInit()` 配置PA0模拟输入。PB5开漏输出依赖外部4.7k上拉。1-Wire使用DWT cycle counter作微秒延时；复位低电平和存在采样阶段关闭中断约550us，数据槽关闭约65us。这样可避免RTOS切换破坏位时序，但会影响高优先级任务和UART响应；时间来自软件估计，必须用示波器/逻辑分析仪和压力场景验证，不能当作实测性能。

## 安全事件处理调整

`hub_safety_trip_submit()` 现在在短临界区把每路故障合并进两位锁存掩码，再通知最高优先级SafetyTask；SafetyTask唤醒并通知ControlTask。ControlTask仍是唯一修改控制状态和继电器GPIO的任务。重复故障合并为同一通道锁存位，因此该路径没有有界事件队列溢出导致的故障丢弃。该函数是任务上下文API，不可从ISR调用。故障清除和手动解锁策略不由此提交。

## 参数、构建与测试

I2C速度100kHz、传感器周期、ADC采样长度、INA配置`0x399F`、CAL 4096、DS18B20等待750ms来自当前设计基线或覆盖最慢转换的保守调度。INA R100、100uA current-LSB、MQ-2 3.3V ADC参考及10k/15k分压在本阶段都是待验证设计输入，不是测量结果；硬件检测后若冲突须先更新ADR和配置。

| 命令 | 结果 |
|---|---|
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/guardian_hub` | PASS；RAM 25,516/131,072 B，Flash 18,452/524,288 B |
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/bridge_s3` | PASS；RAM 33,100/327,680 B，Flash 791,717/1,048,576 B |
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/entrance_cam` | PASS；RAM 33,048/327,680 B，Flash 773,757/1,048,576 B |
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/guardian_console` | PASS；RAM 33,648/327,680 B，Flash 831,957/1,048,576 B |
| `python protocol/tools/generate_wire_contract.py --check` | PASS |
| `python -m unittest discover -s tests/protocol -p 'test_*.py' -v` | PASS，7项 |
| `gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/guardian_hub/include tests/sensors/test_sg_sensor_decode.c firmware/guardian_hub/src/sg_sensor_decode.c -o .tools/test_sg_sensor_decode.exe`；运行可执行文件 | PASS |
| C wire codec / control state-machine GCC测试 | PASS |
| TypeScript运行测试 | NOT_RUN，Node.js未安装 |

命令原始记录见`tests/evidence/2026-12-09_firmware_builds.md`、`2026-12-09_host_tests.md`和`2026-12-09_sensor_driver_host_tests.md`。S3分区上限是2MB软件build profile，不表示实物Flash容量。没有烧录、接线、上电或测量。

## 问题、余项和实物步骤

1. INA219寄存器给出的电流和功率只有在分流电阻和校准参数正确时才有物理意义。确认地址跳线与R100后，使用0/50/100/200mA参考电表记录每路偏差；未完成前保持未标定状态，不启用保护阈值。
2. MQ-2需确认5V模块AO最大值、板载电路、分压精度和ADC参考。完成分压验证及预热/基线实验前，只保留raw和带未标定标识的电压估计。
3. DS18B20上电前核实TO-92实物脚序、外部供电和DQ上拉。用逻辑分析仪测PB5 reset/read/write时序，压力运行期间测SafetyTask最坏延迟和UART丢帧。
4. 按项目的5V SELV方案供电，STM32/传感器共地；绝不接市电，不将此非关键风扇解释成消防或必要通风保护。只有完成限流和接口检查后才允许实物试验；真实烧录和上电由用户确认。

下一项是把Hub USART1 RX/TX DMA与生成wire codec接入LinkTask，做帧校验、TTL检查、请求去重、执行结果返回及Bridge端到端测试。跨重启session ID和上游命令过期验证必须先按ADR 0002解决；现有未标定ON拒绝保持不变。之后再接入节点注册、规则、传感器融合和设备健康模块。当前全栈服务、PCB源工程、机械可制造模型和物理验收仍未完成。
