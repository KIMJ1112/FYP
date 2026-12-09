# Smart Studio Guardian V2.4 Rev.1.0
**2026-12-09 · 完整工程开发规范 / 未制造、未实测**

题目：基于STM32的远程控制安全监控系统设计 / Design of an STM32-Based Remote-Controlled Security Monitoring System。面向真实个人工作室的三设备分布式低压监控、控制及光影交互系统。

## 使用方式
解压到新 Git 仓库根目录，VS Code 打开此目录，安装 PlatformIO，启用 Codex。先阅读 AGENTS.md、PROJECT_CONTEXT.md 和 docs/00_INDEX.md，将 CODEX_START.md 全文交给 Codex。所有功能一次确定；按依赖关系实现和测试，不拆成多个产品版本。三块 PCB 与机械设计和软件可并行推进，但下单/通电/安装必须满足放行条件。文档不是已验证的 PCB/CAD 或成品代码。

权威来源顺序：本版 PROJECT_CONTEXT 与硬件/协议机器可读表 > 本版各设计规范 > 用户原始附件与实测记录（若冲突，记录 ADR 并修订基线）> 历史 V1 / Rev0.1 / Rev0.2。旧 C3、12V、MOSFET负载开关、OLED、裸STM32芯片、备用第四节点必需等旧决策均废止。

## 快速入口
- [工程总定义](PROJECT_CONTEXT.md)
- [开发文档目录](docs/00_INDEX.md)
- [Codex工作约束](AGENTS.md)
- [首轮开发指令](CODEX_START.md)
- [制造前阻塞项](docs/12_RELEASE_GATES.md)
- [BOM](hardware/bom.csv) / [GPIO](hardware/pinmap.csv) / [板卡排针](hardware/headers.csv) / [电气连接矩阵](hardware/net_connections.csv)
- [机械参数](mechanical/parameters.json) / [协议](protocol/wire_contract.json) / [测试矩阵](tests/acceptance.csv)

本包的数字参数标记：USER=用户确认或通断测试，DOC=原始资料标称，DESIGN=工程设计值，TBD=实测/验证缺失。DESIGN 不表示已达成。


---

# 工程基线
版本 V2.4 Rev.1.0（覆盖此前全部架构版本）。项目 Smart Studio Guardian；三套独立供电设备，四个 MCU 固件。用户现有两块普通 S3、一块 S3 CAM、两路 INA219 和继电器；普通 S3 参考 COREBOARD V1.4 双22针，Console N16R8，Bridge 拟用另一 N16R8，均核对实物。无第四块扩展板必需项。

| 子系统 | 职责 | 不负责 |
|---|---|---|
| Hub STM32 | 采集、状态机、时序融合、节点注册/规则、继电器、反馈、保护 | Wi-Fi、JPEG、LLM |
| Hub S3 Bridge | ESP-NOW/MQTTS/UART、缓存、网络状态 | 直接写继电器、替STM32裁决 |
| Entrance | 门磁/PIR、事件报告、抓拍、HTTPS上传 | 入侵最终裁决 |
| Console | 彩屏、旋钮、按键、四区艺术光、发请求 | 直接控制负载 |
| Cloud | 持久化、查询、账号、远程操作请求、证据/AI | 绕过本地保护 |

关键创新：异构控制通信隔离（非算力堆叠）；双触点门磁自诊断；可扩展能力注册；有时序证据的融合告警；电流反馈闭环；实体数据雕塑与数字界面同步；可配置本地规则及只读AI解释。必须通过对照实验量化，不宣称原创算法或工业级安全。

版本决策：使用成品5V适配器三套；CH1=普通5V 0.21A风扇，CH2=5V 0.5W暖白灯。继电器模块不是裸继电器。保留双触点；断网时本地安全运行，但远端节点失联后其信息未知。报警默认不会关掉所有设备；只对相应设备触发锁定。上电默认两路OFF；不重放过期ON。Guardian Console 是独立雕塑，不是Hub有线显示器。


---

# AGENTS.md — Codex 工程执行约束
## 不可擅自更改的约定
- 保留 NUCLEO-F411RE 为权威控制器，HAL + 原生 FreeRTOS；ESP32-S3 Bridge 只负责网络，Entrance 使用 CAM，Console 使用另一普通 S3。所有设备均 5V SELV 供电；CH1 风扇、CH2 LED；继电器 COM/NO，双 INA219。不接市电，不替代消防/必要通风。
- PlatformIO 管理四个独立固件；ESP 使用 ESP-IDF；嘉立创EDA三块自制载板/扩展板，用户焊接；参数化 CAD/3D 打印。云端长期在线。ESP-NOW 控制帧，UART STM32↔Bridge，MQTTS 云消息，HTTPS JPEG；AI只读和生成待批准规则。
- 必须读取 docs 全部、hardware CSV、mechanical/parameters.json、protocol/wire_contract.json 后再修改。实测缺失用 null/TBD；不得猜孔坐标、LCSC编号、板版本、Flash/PSRAM、端子型号。遇到冲突先记录差异，不能隐式覆盖用户选择。
## 实施方式
- 一次建立完整仓库和全部模块边界；依赖顺序编译、联调；未具备硬件时使用显式 mock，mock 编译环境与实物分开。不得把模拟/假数据标注为实测。不得添加无意义防御性层、重复包装或未调用代码；保留协议验证、输入限制、上电安全、超时、鉴权、保护和错误传播。
- 先版本锁定：记录 PlatformIO core、platform、framework、编译器、ESP-IDF组件、FreeRTOS tag/hash、Python/Node 版本；不得用未经验证的 latest。STM32 工程保留 CubeMX .ioc 或等价可追踪 HAL 初始化源；避免重复启动文件/中断入口。
- 所有跨语言协议由 wire_contract 生成/校验，C 逐字段序列化，不直接发送结构体。每一功能有单元测试、硬件测试步骤、验收编号；改接口须同步文档与测试。
- 密钥/密码/真实设备MAC映射/云配置不提交 Git，提供 .env.example 和本地 provision 模板。真实烧录、设备上电、云付费操作、PCB下单由用户确认。
- EDA 若无可用的嘉立创EDA原生接口，则交付连接表、原理图分块、网络/封装审查清单，由用户在EDA完成；不伪造 .epro/Gerber 或 ERC/DRC成功。CAD 允许 OpenSCAD 参数脚本和占位模型；未测参数不输出标为生产的 STL/STEP。
- 每次提交前运行可用构建与测试并记录实际命令和结果；未运行写 NOT_RUN。保留 DEVELOPMENT_LOG.md、docs/adr/、tests/evidence/；禁止编造实验曲线和性能数字。
## 完成定义
全部需求有实现路径和可追溯验收；四固件构建、协议测试、后端前端测试、三PCB和机械装配检查、真实系统测试、云端安全部署均需独立状态。未通过不得宣称完整实物交付。


---

# 文档导航与阅读顺序
| 文件 | 交付内容 |
|---|---|
| 01_REQUIREMENTS.md | 产品需求、场景、状态定义 |
| 02_ARCHITECTURE.md | 数据流、故障域、扩展接口 |
| 03_HARDWARE_PCB.md | 三块PCB、电源、器件电路、布线与制造 |
| 04_FIRMWARE.md | PlatformIO、FreeRTOS、驱动、四固件 |
| 05_PROTOCOL.md | UART/ESP-NOW/MQTT/HTTPS合同 |
| 06_RULES_FUSION.md | 状态机、融合、规则、保护 |
| 07_CONSOLE_UI_ART.md | 实体交互、LCD、灯光 |
| 08_MECHANICAL.md | CAD、外壳、门框、装配 |
| 09_CLOUD_WEB_AI.md | 后端、前端、AI、远程部署 |
| 10_TESTS_DEMO.md | 实验方案与答辩展示 |
| 11_IMPLEMENTATION.md | 仓库结构、并行任务与交付 |
| 12_RELEASE_GATES.md | 待确认项与制造放行 |
| 13_SOURCES.md | 证据来源、差异与修订 |

配套 CSV/JSON 是可直接给代码、EDA 和 CAD 使用的输入；需要测量的值必须通过变更记录回填。


---

# 需求定义
## 真实使用场景
个人工作室中 Hub 放在设备/供电处，Entrance 安在门框上部或旁侧，Console 放桌上，手机/PC在异地访问云端。门磁固定件在门框，磁铁在活动门；PIR与摄像头安装方向可调。每套设备就近5V供电，设备间无信号线。展览可用可拆门框模拟，但真实设备能拆下部署。

| ID | 需求 | 验收方向 |
|---|---|---|
| R01 | SHT31温湿度、MQ2相对响应、DS18B20设备温度 | 数值和质量标识 |
| R02 | 双INA219电压/电流/功率/能量，断电反馈 | 参考表校准、状态一致 |
| R03 | 门磁双触点、PIR、异常线路、节点健康 | 开关门/异常注入 |
| R04 | AWAY/NIGHT入侵风险时抓拍，证据与事件关联 | 实际JPEG和时间链 |
| R05 | Web和Console独立控制两路负载 | 最终执行反馈，不是发送即成功 |
| R06 | 本地保护与规则，网络断开仍工作 | 云/路由器/桥故障注入 |
| R07 | 四区光影状态与实体交互 | 状态优先级和按键体验 |
| R08 | 节点能力登记、配对、心跳、扩展 | 模拟/实板新节点加入 |
| R09 | 云端历史、事件回放、安全异地访问 | TLS、身份/权限、备份 |
| R10 | AI解释、问答、规则草案 | 引用真实证据，禁止执行 |
| R11 | 三块PCB、三套3D打印外壳与负载支架 | ERC/DRC/装配/温升 |
| R12 | FreeRTOS可分析任务、实时性与资源数据 | trace、栈、延迟、压力实验 |

## 状态字典
模式 WORKING（有人活动常态、仅异常告警）、AWAY（布防、30秒退出延迟）、NIGHT（布防、降低装饰亮度）、EXHIBITION（授权演示场景、明显标示；保护不变）。模式不等于安全状态。安全 severity=NORMAL/WARNING/ALARM/FAULT；独立 flags 如 node_offline、sensor_invalid、network_offline、alarm_unacked。安全聚合优先 ALARM > FAULT > WARNING > NORMAL；多个原因并存，不因优先显示而清除。设备 requested=ON/OFF，actuated=ON/OFF，observed=ON/OFF/UNKNOWN，phase=OFF/ON/PENDING/FAULT/LOCKED/UNKNOWN；独立 lock_reason；reported snapshot带 boot_id、seq、age。

### 产品边界
PIR不测人数、不保证静止人体识别；双触点不覆盖所有线路故障；INA219电流不能证明风扇转动/灯光亮度；MQ2不直接输出可信ppm，不做消防报警器；摄像头不做人脸识别或持续监控；非关键风扇并非安全排风。运行状态与数据不可用明确区分。


---

# 系统架构与职责
```mermaid
flowchart LR
  S[Hub STM32 HAL/FreeRTOS] <-->|UART framed| B[Hub S3 Bridge]
  E[Entrance S3 CAM] <-->|ESP-NOW encrypted| B
  C[Console S3] <-->|ESP-NOW encrypted| B
  B <-->|MQTTS| M[Cloud broker]
  E -->|HTTPS JPEG| A[FastAPI]
  M <--> A
  A <--> D[(SQLite + private evidence)]
  A <-->|HTTPS / WSS| W[Web]
  A --> Q[AI read-only service]
  S <--> H[SHT31 / MQ2 / DS18B20 / INA219 x2]
  S --> R[Relay x2 / buzzer]
```
## 数据路径
传感器→STM32采样→有效性→规则/融合→状态版本→UART→Bridge→云/Console。Entrance 门磁/PIR→可靠事件→Bridge→STM32；STM32生成全局 event_id 并返回 capture_request（同一ID），Entrance异步抓拍并走HTTPS；图片不走UART或ESP-NOW。网络不通时事件保留到有界缓存，抓拍失败/无图单独记状态；无SD卡不得承诺长期离线保存。
控制路径：Console或Web请求→Bridge→STM32 ControlTask→继电器→INA219反馈→STM32 final result→Bridge同步请求方和所有观察者。ACK是传输到达，不是执行成功。设备状态以STM32为唯一真值。
## 故障域
云不可达：Hub本地保护、入口融合、Console本地控制可继续（无线信道正常时）；Bridge缓存有限、队列溢出上报；无云抓拍可先暂存有界内存。路由器丢失：Bridge/CAM退回固定规划信道，节点通信不依赖互联网；扫描会短暂影响ESP-NOW，必须测试及显示中断。Bridge失效：STM32仍测本地、保护及本地按键；入口与Console不可达、状态过期；不得宣称完整安防。STM32失效：硬件继电器默认释放；Bridge/Console只显示UNKNOWN，不替代控制。断电重启：无旧ON重放，状态重新同步。
## 扩展设计
node_id（1 Hub、2 Bridge、3 Entrance、4 Console、16~31扩展），MAC绑定；capability bitmap/版本可扩展；注册存储容量初设8节点，超出拒绝并提示。允许配置节点 heartbeat、role、sensor descriptors；新增传感器不改既有控制数据字段。所有节点须经物理配对窗口与白名单登记，未知节点无控制权。扩展性可用协议模拟器验证；真实第四节点需另购或暂时复用非演示节点，不声称当前可同时4节点部署。


---

# 电气与三块PCB设计规范
GPIO唯一表 hardware/pinmap.csv，排针物理顺序 headers.csv；net_connections.csv 为原理图连接矩阵（非EDA导出网表）。Hub使用 NUCLEO Morpho/Arduino 短线接扩展PCB，默认并排而非堆叠（避免遮挡ST-LINK/USB和天线）；不要按照片比例造封装。采用2层1.6mm 1oz 初设，0805与直插件为主，完整地平面与短回流路径。三个板号 SSG-HUB-R1、SSG-ENT-R1、SSG-CON-R1。每个分独立原理图页：电源、MCU连接、传感器、驱动、扩展；电源网络按板局部命名，不跨设备共地（无线）。
## 3.1 供电预算（设计上限估算，不是实测）
| Hub支路 | 预算mA | 备注 |
|---|---:|---|
| NUCLEO | 200 | E5V输入单独分支，500mA上限 |
| Bridge S3 | 650 | Wi-Fi瞬态规划，实测 |
| 双继电器 | 180 | 线圈实测 |
| 风扇 | 210 | 铭牌稳态；启动另测 |
| 灯泡 | 100 | 0.5W/5V |
| MQ2 | 200 | 加热器规划 |
| 传感器/蜂鸣器 | 100 | 规划 |
| 合计 | 1640 | ×1.3=2132mA |
Hub 5V3A，入口 5V2A（CAM 800mA、PIR/输入50mA规划，×1.3≈1.11A），Console 5V3A（24×60mA=1440mA、S3+TFT+外围650mA，×1.3=2717mA）。使用成品隔离适配器，5V额定不使用裸市电电源。按压降/浪涌实测调整，线缆按电流/长度选取，板入口极性防呆；各5V支路独立保险或限流器，按实际启动/线材/连接器定值。2A/3A不是允许通过开发板排针和USB的电流。
Hub E5V=CN7-6，JP5 2–3，JP1移除（核对MB1136实际版本），先外部5V再接ST-LINK USB；E5V 4.75~5.25V/500mA。5V_LOAD、5V_RADIO、5V_SENSOR与E5V从受保护入口分流，负载不走NUCLEO。3V3传感器取NUCLEO 3V3（预算核验），不用多个LDO并联。分支储能候选：入口470uF、radio 220uF、各模块100nF；结合适配器启动特性验证。调试断电或用隔离数据/电源路径，防止UART信号向未上电模块反灌。
普通S3 COREBOARD原理图D1/D2从USB供5V，J1-21通过D3及并联IN-OUT零欧选件接5V。外部5Vin可作为候选输入，先测实际零欧装配和反向电流；外部电源与USB不得未经核验并联；载板可用独立短USB线供电并保留可断开的5Vin跳线。CAM板D3方向与普通S3不同，5V排针不能直接假设可输入，入口通过短USB-C TTL供电，PIR从载板5V取电，不走CAM稳压器；传感器逻辑共地。确认TTL端口5V电压/线损，调试时切换电源路径，USB不可双源并联。
## 3.2 Hub原理图功能连接
- UART PA9→S3 GPIO4 RX；PA10←GPIO5 TX，3.3V，公共GND，100Ω串阻候选；PB10通过NPN开集电极拉低EN（复位脉冲100ms候选，基极4.7k+100k下拉，默认释放），不推5V；桥的配对键GPIO6可选。USART2板载VCP调试；PB4释放JTAG仅保留SWD。
- I2C PB8/PB9 100kHz，全部模块VCC 3.3V，单总线有效上拉约2.2~4.7k；检查各模块板载上拉并联及上升沿。SHT31=0x44候选，INA1=0x40、INA2=0x41（A0上拉配置需按模块焊盘核实）；扫描逐个验证，7位地址，HAL移位一次。
- INA219 R100 0.1Ω；CH1名义21mV，CH2 10mV，先配置±80mV（若启动饱和改±160/320mV），bus 16V或32V量程可按实际选。按分流容差/参考电表校准，建议 current_LSB=100uA，CAL=floor(0.04096/(0.0001×0.1))=4096，power_LSB=2mW。实际峰值、PGA范围与标称电流范围一致；保存每路校准和零点。数据单位mV/mA/mW/mWh。
- MQ2 AO→10k上臂/15k下臂→PA0，5.25V输入对应3.15V；100nF下臂并联候选，采样时间选择足够长，确认AO输出阻抗、ADC Vref及断电注入电流，必要时缓冲/限流钳位；DO不接。5V加热器通风隔热，SHT31不要紧邻。DS18B20三线3.3V外供电，DQ 4.7k上拉，确认TO92脚序。非阻塞转换。SHT31校验CRC。
- Relay1/2：模块5V线圈、跳帽LOW触发；PC7/PB6经4.7k基极、100k基极下拉至GND，NPN集电极→IN，发射极GND，模块IN上拉若不存在按实测补；MCU HIGH→IN LOW→吸合，MCU低/高阻→释放。确认模块IN电流、5V输入兼容、线圈二极管及NO释放。若实测不支持则重新设计接口，不直接连GPIO。每路5V_LOAD→支路保护→COM→NO→INA VIN+→VIN-→负载+；负载-回5V_LOAD地。NC不接，风扇瞬态用合适钳位（反并联肖特基候选，验证电子换相风扇兼容及接点波形），继电器不做PWM。保护值候选风扇0.75A/灯0.5A（需按峰值、导线、熔断曲线和电源短路能力选择）。软件保护不是短路保险。
- 蜂鸣器5V高触发：74AHCT125 5V缓冲（或按输入结构设计NPN/PNP），输入100k下拉，GPIO高→IO高，OE固定使能且未供电时不反灌；测IO需求再定。若模块IO不是逻辑输入则改驱动，不能直接以GPIO供蜂鸣器。PB4外部10k上拉本地键；长按本地停止两路，不能用作复位故障。
## 3.3 Entrance PCB
CAM双1×20母座2.54mm、中心距25.4mm；GPIO按物理朝向 silk 对照，不直接套普通S3封装。双触点：黑COM→GND；黄→GPIO14闭门；红→GPIO21开门。各10k上拉至CAM 3V3、1k串阻、100nF近输入（RC候选），短门线用可锁接头与ESD候选。闭门(0,1)，开门(1,0)，(1,1)/(0,0)持续异常；换向期间允许两端断开。PIR 5V，OUT GPIO1（先测高电平≤3.3V范围；不确定时电平转换）；10k/100k下拉候选视输出结构，串阻1k。GPIO47服务键。CAM天线附近载板/铜/金属避让，镜头及PIR支架可调；预留USB及BOOT/RST。CAM固定DVP由pinmap定义；PWDN低固定/RESET连EN，驱动均-1。SD卡 GPIO38~40，PSRAM35~37，USB19/20，UART0 43/44，启动0/3/45/46，GPIO48板载RGB；禁止复用。实际芯片容量检测（原理图BOM N8不证明有PSRAM）。
## 3.4 Console PCB
普通S3双1×22母座；TFT 1×8 2.54mm 物理pin1→8：GND,VCC,SCL,SDA,RST,DC(A0),CS,BL。模块有XC6206 3.3V稳压与5路肖特基/4.7k逻辑接口，VCC拟5V（不是裸屏电压）；先限流实测3V3内部轨、输入高低电平、背光电流及模块版本后放行。GPIO均3.3V；BL为S8050基极经1k，GPIO7 LEDC高有效，默认下拉关闭，非直接驱动LED。TFT pin1标记和前后方向必须按实物核对。SPI仅写，无MISO；初始5MHz，验证10MHz，规格上限10MHz。EC11电阻网络接3.3V而非5V，S1/S2 GPIO4/5，KEY GPIO6可不装（实物不可按压）。按键GPIO15/16/17、各10k上拉、接地，6×6直插，外壳键帽。WS2812B 24颗：GPIO18→74AHCT125 5V供电、OE低、输入100k下拉、100nF去耦→330Ω→DIN；其他未用输入固定，OE禁用。1000uF/10V近灯带，5V/GND按四光区并联注入，数据四段串联，线序核对箭头。默认亮度30%，全白上限按电源实测限流；不要通过S3输出供灯带。GPIO48板载灯保留，GPIO35~37预留PSRAM；启动脚与USB/JTAG避免冲突。
## 3.5 制造和布局
Hub预留 Nucleo 70×82.5及接口短线；Relay 50×26×2，孔距44.5×20.5、孔径3.1；INA位置按实测，载流端子与逻辑区分。入口和Console使用可拔插母座，天线超出地板边缘或按厂家净空；ESP模块区域不放金属螺柱。所有连接器标电压、pin1、信号方向、通道和板版本。优先锁扣端子，不靠杜邦线作为正式连接。电源主干初始≥2mm或铺铜，负载支路≥1mm、信号0.25mm候选；用铜厚/温升/长度/制造规则核算；高电流回流直接电源入口，ADC远离继电器，I2C短走线。每板测试点5V/3V3/GND、UART/ADC/继电器输入、门磁/PIR、LCD/RGB。嘉立创EDA输出：原理图源、PCB源、封装库、PDF原理图、网表、BOM、装配图、Gerber/钻孔仅放行后。先ERC与逐网人工审查，再DRC、3D装配与1:1纸样、首板空板通断、限流上电；不允许仅凭AI生成文件直接下单。


---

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


---

# 通信协议（V1 wire contract）
以 protocol/wire_contract.json 为字节定义。各消息序列化按字段顺序和固定长度；整数小端，UUID 16 bytes 标准网络字节序，不发C struct。24字节头+≤224 payload+2 CRC≤250字节；CRC-16/CCITT-FALSE覆盖头+payload，CRC字段小端。UART采用COBS编码+0分隔，超长帧丢弃至下一个0，校验版本/长度/CRC/dst。ESP-NOW直接发送原始packet；不发COBS。CRC不是加密。未知版本/非法枚举/非法长度拒绝，未知type忽略并计数。版本变更新增契约，不隐式改变旧字段。
## 可靠性及路由
boot_id=每次启动随机32位非零；seq从1递增，接近回绕重新建立会话；身份为(src,boot_id,seq)。ref_boot_id/ref_seq用于ACK指向对端收到的帧，ACK自身有序号，不再请求ACK。所有路由均经Bridge；转发保留逻辑src/dst、boot_id/seq，ACK为逻辑接收端发回（Bridge不假装STM32确认）。无线peer MAC和逻辑源角色绑定；转发入口/控制台仅允许已登记的消息类型；云请求由Bridge以src=5、自己的会话序号域封装，隔离其他源。MAC层回调成功不等于应用收到。可靠消息（HELLO、ENTRANCE_EVENT、COMMAND、COMMAND_RESULT、CAPTURE_REQUEST/STATUS、CONFIG、EVENT）请求ACK；ACK timeout 200ms，最多重传3次，指数退避200/400/800ms，保持同一seq；收端对重复消息回ACK但不重复业务副作用；TTL超过不执行。每源最近64个seq滑窗，处理有限乱序；新boot_id通过已认证HELLO重建；旧boot拒绝。普通heartbeat/telemetry可丢，snapshot每秒及变化推送，缺失触发快照请求。cmd_id 业务幂等缓存至少最近64条/10分钟，最终结果可再次发送。STM32重启丢缓存时以会话变更、期望状态版本及拒绝旧命令保证不重放。COMMAND expected_state_rev 用于SET_CHANNEL/SET_MODE/UNLOCK（比较目标相关状态的统一控制版本，仅控制/模式/锁状态变化递增，不随遥测递增）；ALL_OFF/ACK不依赖版本但仍验证权限/新鲜度。COMMAND value为0/1或mode枚举；target=1/2设备、0全局；ACK_ALARM确认当前未确认告警，旧版本拒绝或重新查询；UNLOCK只能在本地条件恢复且授权后。TTL为接收后的剩余有效期，发送者/Bridge按其单调排队时长扣减；STM32从接收计时，云另外检查UTC expiry；不能把不同设备uptime直接相减。
## Wi-Fi 与 ESP-NOW 共存
家庭/实验室路由器设置固定2.4GHz信道（初设6，实际选择1/6/11低干扰并全节点统一）；Bridge与CAM STA同信道，Console可仅启动STA接口不连接AP并固定信道。所有ESP-NOW peer channel=0或明确共同信道。路由器断开后回到规划信道，限制扫描周期、尽量维持本地无线；扫描期间可能短时丢包，不能宣称路由器掉线完全无影响。首次配置采用本地USB provision文件/物理按键窗口，手动录入MAC，唯一PMK、每peer LMK，使用加密单播；拒绝未授权peer；不使用默认密钥、开放广播控制。ESP-NOW 250B兼容基线。节点每1s heartbeat，3s stale/5s offline初值；Entrance每1s发送完整ENTRANCE_EVENT状态（变化可靠、周期状态可不ACK），离线不将门状态判为关闭。时间关联使用Hub接收单调时间，记录节点原始uptime/延迟估计；云UTC经SNTP取得并标time_quality。未同步不伪造绝对时间。MQTT/HTTPS TLS验证证书必须有可信时间或明确的安全时间初始化。
## 云接口
topic prefix `ssg/v1/sites/{site_id}/hubs/{hub_id}`：
| suffix | 方向 | QoS/retain |
|---|---|---|
| /telemetry | Bridge→cloud | 0/false |
| /state | Bridge→cloud | 1/true（含boot_id/时间，前端判断过期） |
| /events | Bridge→cloud | 1/false |
| /availability | Bridge→cloud | 1/true（LWT offline，另判断TTL） |
| /commands/request | backend→Bridge | 1/false |
| /commands/result | Bridge→backend | 1/false |
| /config/request | backend→Bridge | 1/false |
| /config/result | Bridge→backend | 1/false |
JSON envelope: schema_version=1, site_id, hub_id, source_id, boot_id, seq, ts_utc ISO8601 or null, uptime_ms, time_quality, payload; event_id/cmd_id UUID文本。所有量用整数wire单位；JSON无效数值用null+quality，不用NaN。云命令带cmd_id, op,target,value,expected_state_rev, issued_at, expires_at（5s候选）和用户审计引用。Bridge校验TLS来源、topic、时间和消息字段，拒绝过期/retained命令。MQTT重连用非持久命令订阅会话（或明确丢弃过期），不重放ON。结果为received/pending/executed/rejected/failed/expired；ACK不直接作为UI执行成功。
HTTPS `POST /api/v1/device/evidence/{event_id}` Content-Type image/jpeg，设备独立凭据、site作用域、限制512KiB候选，SHA-256服务端计算，唯一event_id+source_id，重复同hash返回成功；不同hash冲突记录，不任意覆盖。上传可能先于事件：暂存关联记录，待event到达关联，超时回收。状态queued/captured/uploaded/failed/expired，失败不改变告警。云端不主动下载摄像头流，不将JPEG塞MQTT。

### 编码补充
quality_mask 的 bit0~3 对应四个环境字段不可用（1=无效）；具体质量通过SENSOR报告，channel质量字段用枚举。SNAPSHOT flags 按合同；bool仅0/1。能量使用u32 mWh，累加保留子mWh精度并处理上限，不因回绕显示负数。事件与命令UUID可由ESP/云随机生成；STM32无硬件RNG时用设备唯一ID+经持久化维护的启动计数+事件序号经哈希生成UUID（非认证密钥），确保重启不复用；boot_id同样需可靠不复用，不能使用固定值。配置范围建议exit_delay 0~120000ms、fusion_window 1000~30000ms、各电流限值0~经实测批准的支路最大值、温度0~经实测批准上限；布防/解锁等必须经身份与本地条件检查，CONFIG_SET仅来自经授权云/本地管理；配置结果回传实际生效版本。可扩展节点传感器编码须通过协议版本/新增注册描述扩充，不允许未知数值直接进入规则。


---

# 安全状态、融合与规则引擎
## 本地设备控制状态机
启动：输出OFF，observed UNKNOWN，等有效电流后判OFF；每路独立。命令：校验来源/版本/TTL→检查锁/测量质量→PENDING→执行GPIO→等待稳定反馈→EXECUTED或FAILED并断开对应路。保护优先于所有ON；OFF可在通信正常时请求且不被普通锁拒绝。本地停止键长按2s执行ALL_OFF并记录；本地ACK短按只静音，不解锁。UNLOCK需异常已消除、有效测量连续5s、授权本地确认（Console ACK长按进入菜单后专门确认，或Hub本地键维护模式；远程仅提交请求），解除后保持OFF。开机不得恢复ON；断网不强制关闭所有正常负载，本地规则仍有效；本地安全传感器失效时禁止相关ON并按安全策略关断已开启路。入口节点失联不单独切断无关风扇/灯。
电流反馈位置在继电器NO后，因此OFF时负载端电压/电流趋零；ON时电流阈值判断负载存在。电气异常（OFF仍有电流→疑似粘连/外部供电，告警不能保证物理断开，需人工切断；ON无电流→开路/断线，关闭并锁定；ON过流→关闭并锁定）。不将继电器GPIO状态冒充实际负载反馈。
初始实验配置（不是器件安全额定阈值）：CH1 fan min_on=50mA、max=450mA；CH2 lamp min_on=30mA、max=200mA；OFF ≤10mA；ON反馈等待500ms、启动豁免300ms仅用于普通反馈/短时阈值，严重过流不豁免且硬件保险始终有效；稳态超过阈值连续3个100ms样本触发；OFF反馈超过1000ms异常。测启动峰值、零漂、实际稳态后修改阈值和滞回，禁止以默认值声称真实保护性能。DS18B20安装在CH1表面，温度上限50°C初设（仅演示非关键风扇，实测选定）；超过3样本关断CH1，解除低于45°C且人工确认。DS18B20与SHT31不能互代。蜂鸣器ALARM间歇鸣响、FAULT短提示，ACK静音当前事件；新告警重新提示。硬件保险负责短路，软件不得作为唯一保护。
## 入侵融合
模式WORKING/EXHIBITION默认记录门/PIR不触发真实入侵报警；EXHIBITION专门提供受控演示布防入口，明确标签，设备保护不改变。AWAY/NIGHT布防：进入模式30s退出延迟，延迟结束后闭门正常才armed，否则WARNING并提示门未关；门变化与PIR事件窗口10s（设计值），使用Hub接收时间及节点序号去重；door_open单独WARNING，PIR单独WARNING；两种证据均有效且差值≤10s→ALARM INTRUSION_RISK，触发capture_request。PIR预热/门故障/离线不参与融合；门故障→FAULT；无数据不能视为无入侵。事件使用UUID、模式、证据时间、来源、规则版本；报警同一episode去重，恢复条件为门关+PIR低稳定10s，保留历史和未ACK标志。PIR持续高不能证明人员仍在室内，记录为motion indicator。摄像头仅补充视觉证据，不承担识别或裁决。
单传感器基线A=门开触发，B=PIR触发；融合C=窗口内两类事件；使用相同带真值的事件记录回放，比较误报/漏报、延迟，不能假设融合必然更优。规则参数保存并版本化，实验对照统一数据。环境MQ2只做加热预热后的相对基线与变化，先记录稳定曲线后设置阈值，初始气体规则关闭，不能标注ppm。禁止用燃气或明火演示；用明确标注的模拟输入/安全的实验方法，经实验室批准后进行真实气体测量。
## 规则数据模型
条件为有限字段枚举+比较符+持续时间+滞回；动作仅 SET_CHANNEL/ALERT/REQUEST_CAPTURE；不运行用户脚本。建议规则槽位8，固定规则模板与可配置参数（wire CONFIG_SET keys）；规则示例：温度>30°C持续10s且CH1健康→请求ON，低于28°C持续10s→请求OFF，默认禁用、冷却30s。规则走ControlTask，保护永远覆盖；用户手动操作可暂停舒适性规则10分钟候选，安全规则不可停用；避免多个规则交替控制，优先级：保护>本地停止>授权手动>舒适自动化。后端草案采用同一schema；审核时映射成支持的配置key，未知表达式拒绝；多key配置用后端逐项写入并在完成前保持规则禁用，若失败显示部分应用与恢复步骤，不宣称原子事务。配置范围/类型在Hub再次检查。


---

# Guardian Console：Living Section / 空间生命剖面
## 艺术设计目标
不是电子盒加灯带。采用横向地形剖面雕塑：四组半透明薄片构成连续起伏的空间轮廓，底部暗藏LED槽，每个光区6颗；光影折射在层叠曲面中形成慢呼吸/流动。底座哑光暖灰或白色，灯罩乳白透光PETG/PLA候选，面板深灰，隐藏线材，螺丝从底部拆卸。桌面长边220mm、深120mm、总高180mm为设计包络（不等于已装配模型）。后排四组光区并列可每组沿深度约100mm设置灯带，避免四段总长400mm硬塞到220mm宽度。每组占约44~48mm宽；灯带槽长104mm、宽11.5~12mm、深3mm候选；用可拆光导/薄片进行漫射，灯带不能锐折，四段软线串联数据，电源并联从底座进入。透光测试片先验证1.0/1.5/2.0mm厚和10~20mm光源距；实际可用打印体积决定分件。
## 光语义
| 区域 | 像素 | 正常 | 变化/异常 |
|---|---|---|---|
| Z0 环境 | 0~5 | 青白慢呼吸 | 温湿度趋势、MQ2警告琥珀 |
| Z1 活动 | 6~11 | 低亮青绿 | 门开波纹、PIR流动 |
| Z2 设备 | 12~17 | CH1/2各3颗，暖/冷白 | 运行功率映射，故障橙 |
| Z3 安全 | 18~23 | 柔和绿色 | WARNING琥珀、FAULT紫/琥珀、ALARM红 |
全局优先级 ALARM > FAULT > OFFLINE > WARNING > interaction > ambient；报警红缓慢脉冲≤1Hz，避免快速闪烁；离线低亮琥珀并在TFT写明，不能显示正常。不要仅靠颜色区分，LCD同时写文字和图标。非报警亮度≤30%，夜间≤10%初值，始终有软件功率限制。24×60mA=1.44A规划最坏；60颗/米名义24/60=0.4m；图片标注裁剪单元16.30mm（24×16.30=391.2mm，和名义间距略不同），实际按焊盘截6颗一段，先量长度，不按400mm盲裁。宽10mm、厚1.9mm为商品图标称。
## TFT界面
GMT024-8p10p-SPI V1.1，240×320竖屏原生，界面横向320×240候选需MADCTL与可读性验证。SPI2仅写，5MHz初试、10MHz上限，RGB565；一帧153600B，在10MHz理论传输至少122.88ms（约8.1帧/s，不含开销），采用局部更新而非30/60fps宣传。内部DMA buffer如40行×320×2=25600B，双buffer候选；PSRAM存图标/历史缓存，不默认DMA可直接读PSRAM。初始化reset、sleep out及等待、COLMOD RGB565、MADCTL、INVERSION按屏幕实测，DISPON；测试四色、文字方向、边界无偏移。背光PWM 1kHz候选，高有效。
页面：Overview（NORMAL/告警/离线、模式、温湿度）、Environment（温湿度/MQ2相对变化）、Devices（两路requested/observed/phase、mA、mW、能量）、Entrance（门/PIR/摄像头证据状态）、Events（最近8条事件与ACK）、Settings（模式、亮度、网络、设备信息/解锁请求）。旋钮仅滚动/选择，独立ACK确认，不依赖EC11 KEY。英文简洁标签便于答辩，Web可中英切换候选。所有数值单位与质量标签明确；超过5s旧数据变灰并提示STALE/OFFLINE。
CH1/CH2短按只请求相反目标状态（基于最新reported；UNKNOWN不允许盲目ON），显示PENDING直到最终反馈；ACK短按确认当前告警或菜单；长按进入设置；菜单需明确确认键；按键消抖30ms、长按1s，防止一次操作产生两个动作；配对/重置需专门维护菜单并要求用户物理确认。屏幕告警不覆盖所有导航，用户可查看原因。外观需有清楚的电源、CH1、CH2、ACK标记和可拆底盖。


---

# 参数化机械与真实部署
单位mm，统一CAD坐标：每块板俯视，USB/指定参考边朝下；局部原点按板左下角；装配坐标原点底座左前下角。所有 vendor 参考、计算尺寸、实测分开。mechanical/parameters.json是数据输入；未测坐标null禁止生成可直接下单的封装或生产STL。OpenSCAD/FreeCAD可由Codex生成参数化源、3D装配、STL/STEP（视可用工具）；用户核查切片与实物，先做配合小样。禁止从图片比例反推未标注孔距。
| 部件 | 初始包络 | 结构 |
|---|---|---|
| Hub | 180×120×65 | 底盘/上盖、NUCLEO和扩展板并排、继电器/INA接线端、通风与可拆安装 |
| Entrance | 90×60×45 | CAM与PIR并排或上下布置、镜头/透镜独立开口、墙挂背板和可调角度 |
| Console | 220×120×180 | 底座+斜面UI+4段光雕可拆件，屏幕可横置，内部光源槽 |
| 风扇 | 50×50×10.5本体 | 独立支架、防护网、M3/M4实际匹配、线应力释放 |
| 灯泡 | φ15本体 | 可拆固定环/灯座、通风、不压电极 |
| 门磁展具 | 约240×200底座、180×160活动门候选 | 固定框和活动门用铰链、磁铁可调槽，入口节点独立可拆 |
这些是空间预算，不是最终可制造尺寸；若真实布局不适配允许扩大包络并记录ADR。Hub尤其需检查70×82.5 Nucleo与两个50×26继电器、S3、INA、接线空间是否足够，不能强行按180×120布局。MQ2热源独立通风仓、远离SHT31与塑料表面，SHT31测外部空气不测箱内热；DS18B20绝缘贴合风扇外壳，不能阻挡转动。风扇进/出风无遮挡、两面护网按安装环境。5V电线单独应力释放，USB和端子可达；外壳不宣称防水/防火等级。
## 已知CAD参数
普通S3 COREBOARD V1.4尺寸图：主PCB约27.94×57.15，含天线总长63.39；两排中心距25.4，22针×2，首末中心距53.34，纵向板边至首末约1.91；天线突出处及USB插头外廓留空。CAM厂家图62.7×28，排针20×2、2.54、中心距25.4，首末48.26；安装孔φ3（用户商品资料），孔位置/实际板高/镜头坐标实测。TFT模块规格书第4页：42.72×70.30板、1.2板厚、VA 37.42×49.66，四孔中心距37.72×65.30，边距约2.5，孔径图示约2.1（实测确认），最大总厚12.5，背部元件区域最高2.5；1×8间距2.54、首末17.78；裸屏42.72×60.26不是模块PCB。窗口初始可按VA略留0.3mm四周，中心/方向先按实物测；压边仅固定PCB，不压玻璃。留排针/线弯空间，安装柱孔径和螺钉实际匹配（TFT小孔不使用M3硬塞）。
## 门磁与演示
真实门框固定传感器，磁铁固定活动门，导线不经过门轴；通过长孔支架微调间隙，实际测试闭门触点可靠导通、开门可靠释放以及最大距离。PIR与镜头瞄准门内活动路径，避免直接朝公共区/窗户/热源，位置根据实测覆盖；不以商品角度保证检测距离。壁挂底板用螺丝/可移除胶等合适固定方式，电源短线就近走；台上演示使用同一入口节点及可拆门磁，门框只用来模拟真实开门、无需把主控及Console绑在同一板上。打印建议2~2.5mm墙、0.2mm层高、3壁、M3热熔螺母候选，具体按材料/打印机实测；公差初始0.3~0.5mm；热熔孔和螺钉需按实际型号试样。设计止口、盖板、导线槽、圆角、支撑与重心，Console防倾倒，模块可维护。输出 part清单、装配爆炸图、打印方向、材料和紧固件BOM；所有版本参数化。


---

# 云端、Web与AI
## 部署目标
长期在线的VPS，初始规划2 vCPU/2~4GB RAM/40GB磁盘（候选非采购承诺）；Docker Compose 服务：Caddy/Nginx反代、FastAPI、MQTT Mosquitto、React静态站点、SQLite持久卷及私有JPEG目录。单站点低并发适用SQLite WAL，单写入者/事务，定期备份及恢复验证；多站高写入量未来迁移PostgreSQL不影响当前架构。公网仅HTTPS 443和MQTTS 8883（80可用于证书签发/跳转，SSH限制IP或VPN）；1883、数据库、容器内部管理端口不暴露。云域名与证书由用户提供；设备校验CA/hostname，不关闭TLS验证。ESP32和浏览器从室内主动连接云，不需要家中公网IP。Broker禁匿名、每设备独立账户/ACL，仅Bridge允许本hub state/event和接收本hub命令，摄像头只需HTTPS设备凭据；Web不直连broker。服务端管理员密码哈希（Argon2id等成熟库）、会话安全cookie HttpOnly Secure SameSite、CSRF防护、登录限速、角色 viewer/operator/admin。WS通过同一认证并核验origin。JWT若采用须短时和撤销策略，不重复两套认证。凭据配置通过.env/secret挂载，日志脱敏，设备凭据可撤销。部署文档含防火墙、TLS、首次账户、健康检查、升级回滚、自动重启、备份恢复。不要向公众开放控制或摄像头。
## 后端目录和数据表
`app/api`, `auth`, `mqtt`, `domain`, `models`, `services`, `ai`, `storage`, `config`, `tests`；Pydantic验证输入，迁移脚本维护表版本。所有时间UTC，UI本地时区显示；遥测按site/hub/source/boot/seq去重；服务端received_at单独保留。
| 表 | 关键列 |
|---|---|
| users | id, username, password_hash, role, active |
| sites/hubs | id, owner, label, firmware, last_seen |
| nodes | hub_id,node_id,role,capabilities,boot_id,last_seen,health |
| telemetry | hub_id,source,boot_id,seq,received_at,event_time,quality,payload_json |
| state_latest | hub_id,boot_id,state_rev,received_at,state_json |
| events | event_id,hub_id,type,severity,time,received_at,evidence,rule_version,ack_at |
| commands | cmd_id,hub_id,user_id,op,target,value,expected_rev,expiry,result,reason,created_at,finished_at |
| evidence | event_id,node_id,path,hash,size,received_at,status |
| configs | hub_id,config_rev,desired,applied,status,author |
| audit | id,actor,action,resource,ts,result |
| ai_reports | id,scope,model,input_event_ids,output_json,status,created_at |
索引hub+time、events severity/time、commands hub+created；unique键保证MQTT重送幂等。Telemetry每1s快照云上行可汇总为5s定期（变更即时），历史保留30天原始、90天分钟聚合、事件90天、图片7天候选，可配置且遵守隐私/导师审批；图片私有目录，不由静态公开服务提供。备份每日加密、保留7天候选，恢复演练。容量例：5s一条=17280条/天/Hub，实际按JSON与索引测算；抓拍数量上限与磁盘阈值告警，不无限存。
## REST / WebSocket
统一 `/api/v1`；认证主体限定site；分页cursor或limit≤200；错误明确HTTP 400/401/403/404/409/429/503，命令提交202表示排队，不是完成。核心API：
| 方法 | 路径 | 含义 |
|---|---|---|
| POST | /auth/login, /auth/logout | 登录/退出 |
| GET | /me, /sites, /hubs/{id}/state | 会话和快照 |
| GET | /hubs/{id}/nodes, /telemetry?from=&to=&metric= | 节点/历史 |
| GET | /hubs/{id}/events, /events/{id} | 事件和证据链 |
| GET | /events/{id}/image | 鉴权JPEG |
| POST | /hubs/{id}/commands | 提交目标ON/OFF、模式等 |
| GET | /commands/{id} | 状态/最终结果 |
| POST | /hubs/{id}/config | 校验并提交配置 |
| GET | /hubs/{id}/config | desired/applied/revision |
| POST | /ai/explain, /ai/query, /ai/rule-draft | 只读AI |
| POST | /device/evidence/{event_id} | 设备上传 |
| WS | /ws/hubs/{id} | state/event/command/node更新 |
WS消息 `{type,hub_id,revision,payload}`；重连先GET快照再订阅，以boot_id+快照发送seq/接收顺序识别新旧，控制state_rev只用于命令并发校验，旧状态丢弃；后端判断Hub freshness，离线命令拒绝或过期，不自动排队到下次启动。用户远程ON需明确目标和当前反馈，OFF允许请求（在线才可执行）；确认告警与解锁分开。审计记录所有操作及拒绝原因。
## Web界面
React+TS+Vite，ECharts，响应式；页面 Overview（四类状态卡、拓扑在线、两路控制、电流/环境趋势）、Environment（温湿度、MQ2 raw/relative、设备温度、区间选择）、Security（门/PIR时间线、模式、事件抓拍）、Devices（电压/电流/功率/电量、反馈、锁定）、Events（筛选、关联证据/操作日志、导出CSV）、Rules（有限规则模板/预览、已应用vs待应用）、AI（历史问答、事件解释、规则草案）、Settings（设备/节点、权限、保留周期、连接状态）。统一英文标签+可选中文，浅色高密度、告警明确；图表无数据时显示缺失而不是零；远程按钮PENDING、失败显示reason，不乐观更新。事件图片默认缩略/点击，权限与保留；Demo数据单独标识，不能混真实数据库。前端请求/WS权限测试与手机布局。
## AI
采用可替换LLM适配层（服务端API密钥，不写固件），提供 rule-based fallback；只将必要的数值、规则与事件ID传入，不默认上传摄像头图或私人信息。输入数据需标来源和质量；输出结构 `{summary, evidence_ids, uncertainty, suggested_checks, rule_draft?}`，校验引用存在，不允许虚构。用户问“为什么报警”返回门开/PIR时间差、模式、规则及抓拍状态；“过去24h”由后端SQL先计算，再由LLM解释；规则草案只生成支持字段和范围，人工审核后由普通配置API下发，AI不拥有执行工具。处理外部文本作为不可信数据；LLM超时/失败不影响控制；区分AI推断与硬件事实。评估事实一致率、引用覆盖、响应时延、成本，使用真实事件或标记合成测试集。


---

# 测试与答辩演示
所有测试记录日期、git commit、PCB版本、firmware版本、仪表、原始文件、环境、实际结果和结论。tests/acceptance.csv为执行矩阵；目标是初始建议，导师批准后冻结；未测 NOT_RUN。禁止以模拟代替实物结果。涉及摄像头先征得参与者同意，不拍无关人员；遵守项目伦理和风险审批。
## 实验设计
1. FreeRTOS实时性：在正常/高日志/无线拥塞时用GPIO标记与逻辑分析仪或单调计时测SafetyTask周期/抖动、控制命令到GPIO、GPIO到电流反馈、队列占用与栈；至少各100次，p50/p95/max，比较阻塞实现或关闭网络压力时的基线。软件目标20ms检查周期、已接收有效保护事件至GPIO≤50ms（不包含采样窗口和继电器机械动作），需实测。
2. 融合对照：设计门开有PIR、门开无人活动、PIR无门开、门持续开、传感器离线/预热等场景；有授权志愿者记录真值“布防下模拟入侵/正常干扰”，每场景至少20次候选，统一日志回放A门磁/B PIR/C融合。统计TP/FP/TN/FN、precision、recall、F1、误报率、漏报率、延迟；离线单独统计，不把未知当TN。给出置信区间或样本限制。对照结果可能融合降低误报但漏检增加，实事求是。
3. 闭环：两路单独和同时ON/OFF、负载断开、反馈异常注入（使用限流电源/安全模拟，不故意短路/过热）、重复命令、过期ON、ACK不解锁。INA219用参考表测0、约50/100/200mA与启动峰值，记录偏差及校准，目标稳态误差≤±(5mA+5%读数)候选；电流不证明实际运动。硬件上电100次候选观察继电器不误吸合（包括STM32 reset和Bridge reset）。
4. 无线与故障隔离：1/3/5/10m或实际室内距离、门关闭/墙体遮挡；每点100条序号消息，记录应用ACK成功、重试、RTT、RSSI（可用时）、丢包；云断开、AP断开、Bridge断电、节点断电，验证本地保护、状态stale/offline、重连无旧ON。扩展节点用协议模拟器测试注册/未知capability/容量上限，若有第三块普通S3再做真实节点实测；标清模拟与实物。
5. 电源/机械：满负载、Wi-Fi TX和全白RGB、电源线压降、5V/3V3最小值与复位次数、连续运行8h候选、温升（特别MQ2、LDO、灯带、端子）；实际插拔装配，摄像头视野、PIR覆盖、门磁开闭距离、按键手感、打印件稳定性。不能以适配器铭牌代替测量。云TLS/ACL/非授权访问、备份恢复、图片删除；AI用带标准答案事件，统计证据与事实错误。
## 答辩可执行流程（约8分钟，按现场调整）
| 时间 | 演示 | 可观察证据 |
|---|---|---|
| 0:00–1:00 | 展示三独立设备及PCB，主控/通信解耦 | 实际供电线、无线拓扑、RTOS任务/日志 |
| 1:00–2:00 | Console旋钮浏览环境，按CH1启动风扇，Web同步；Web开CH2灯 | 风扇/灯实际动作、mA/mW、最终执行ID |
| 2:00–3:30 | 门框闭合/打开，先WORKING记录；切AWAY并等布防延迟，再开门和移动 | 双触点状态、PIR、融合时间线、雕塑红光/蜂鸣、图片 |
| 3:30–4:15 | 通过可拔门磁连接模拟双触点异常 | FAULT而不是误报门关闭 |
| 4:15–5:15 | 关闭云连接（不关闭本地无线），Console控制，注入安全反馈异常 | 本地保护优先、锁定、Web标离线 |
| 5:15–6:15 | 恢复网络，展示无旧命令执行、事件补传 | 重连、快照、历史时间 |
| 6:15–7:15 | AI解释事件与规则草案，仅人工确认 | 引用event_id和实测数据，不直接控制 |
| 7:15–8:00 | 展示扩展注册、测试图表与机械拆装 | 可重复数据、模块化真实部署 |
布防延迟可在演示前配置合法较短值并标明，不能隐藏系统限制。准备备用网络与本地记录、预先录制真实测试视频（明确是录像），不以假数据装实时。答辩设备摆放：Hub和风扇/灯一侧，独立入口门框另一侧，Console在观众前，Web投屏；不要求所有设备装进一个模型。实际门框安装演示可用照片/视频和同一可拆设备。


---

# 实施与交付计划
完整范围一次冻结；代码与硬件设计并行，不把验证门槛等同MVP删功能。
```
Smart-Studio-Guardian/
  AGENTS.md / PROJECT_CONTEXT.md / README.md / CODEX_START.md
  docs/ + docs/adr/ + DEVELOPMENT_LOG.md
  hardware/ {bom.csv,pinmap.csv,headers.csv,hub/,entrance/,console/}
  mechanical/ {parameters.json,src/,assembly/,exports/}
  protocol/ {wire_contract.json,generate/,vectors/,include/}
  firmware/ {guardian_hub/,bridge_s3/,entrance_cam/,guardian_console/}
  backend/ {app/,migrations/,tests/,pyproject.toml}
  frontend/ {src/,tests/,package.json}
  deployment/ {compose.yaml,.env.example,broker/,proxy/,backup/}
  tests/ {acceptance.csv,evidence/,integration/,simulation/}
  experiments/ {raw/,analysis/,figures/}
  references/
```
每个固件保留platformio.ini、src/include/lib/test及编译版本；ESP-IDF CMakeLists、sdkconfig.defaults、partition CSV、board JSON；STM32 HAL/CubeMX和FreeRTOS源/许可证。共享协议使用生成的C头/Python/TS定义或一致的手写codec经golden vectors约束。前端类型来自API schema。Git忽略.pio、node_modules、.env、设备MAC和实测私密图片；原始实验数据按合规方式归档。
| 工作包 | 输出 | 依赖/并行 |
|---|---|---|
| W0 基线 | 锁版本、目录、审查、测量表 | 立即 |
| W1 协议 | codec、golden vectors、模拟节点 | W0 |
| W2 STM32 | HAL、RTOS、驱动、状态/规则 | W0/W1 |
| W3 Bridge | UART、ESP-NOW、MQTTS、缓存 | W1 |
| W4 Entrance | 门磁/PIR、CAM、HTTPS | W1 |
| W5 Console | TFT、EC11、RGB、交互 | W1 |
| W6 Cloud/Web/AI | API、数据库、UI、部署 | W1；mock并行 |
| W7 PCB | 三套源设计、连接、ERC/DRC | W0与电气实测；与软件并行 |
| W8 CAD | 参数源、装配与打印 | W0；最终依赖PCB/尺寸 |
| W9 系统验收 | 实物、云端、实验、答辩 | W2~W8 |
实际实施推荐顺序：先完整仓库与协议/后端mock，再并行四固件、EDA、CAD；先在现有板做接口/供电测试，三块PCB同批放行可减少重复下单；之后整机联调与实测。每个工作包写实现/验证/剩余问题，不重复询问已定选型；缺实物测量仅阻塞对应制造步骤。Codex不能保证通过聊天访问本机嘉立创EDA GUI；若用户环境支持脚本/导入方式则可协助生成真实源文件并在EDA验证，否则提供网表/封装坐标/连接矩阵和手工步骤。CAD建议OpenSCAD脚本（文本可控）+FreeCAD复核装配；若要曲面复杂造型，可用参数化多片模型，输出STL前检查封闭实体/干涉。
## 交付成果
四个可编译固件、可重复部署云端、完整Web、AI受限服务、协议和测试；三份嘉立创EDA原理图/PCB源与放行后Gerber/钻孔、BOM和装配图；机械参数源、STL/STEP与装配说明；实际测试记录、实验分析脚本、论文图表、演示脚本；部署/使用/维修手册。所有交付分清设计稿、构建验证、实物验证。


---

# 制造放行与待测量清单
当前状态：设计基线已编制，全部实测 NOT_RUN。无需等待以下全部参数才开始软件、原理图与参数化结构设计；只阻塞相关制造/通电节点。
| ID | 需要获得的证据 | 放行影响 |
|---|---|---|
| G01 | 两块S3实际丝印/板版本、N16R8容量读取、USB/5Vin D3与IN-OUT装配 | Hub/Console封装、电源 |
| G02 | CAM实际Flash/PSRAM、OV3660识别、USB供电路径、镜头位置及孔坐标 | 入口板/抓拍 |
| G03 | TFT模块5V入口/内部3V3电压、BL电流、SPI色彩/方向/10MHz波形、孔位和高度 | Console PCB/面板 |
| G04 | 继电器LOW触发IN电流、默认释放、线圈保护、触点DC规格、模块高度 | Hub驱动/电源 |
| G05 | INA219地址焊盘、尺寸/孔位/高度、电流校准；风扇启动/堵转等安全额定数据、灯泡实际电流 | Hub PCB与保护阈值 |
| G06 | MQ2 AO最大值/加热温升、PIR高电平及预热、DS18B20脚序、蜂鸣器输入 | 相关驱动及热设计 |
| G07 | 门磁安装间隙/磁铁尺寸、EC11轴径轴长/3.3V输出、按键脚距高度、灯泡固定方式 | 机械装配 |
| G08 | NUCLEO实际MB1136版本、排针与板高/孔坐标；板卡及线材实际配合 | Hub CAD |
| G09 | 电源实际型号/额定、线材、限流测试工具、示波器/万用表/卡尺/焊接/打印条件 | 上电与打印 |
| G10 | 3D打印尺寸/材料、真实部署距离/门框安装、箱体外形限制 | CAD最终尺寸 |
| G11 | 云厂商/域名/地区/账号/预算/截止日期、2.4GHz路由器信道控制权限 | 云部署及无线验证 |
| G12 | 导师任务范围、风险评估和伦理审批（摄像头及人体实验）、采购许可 | 实物实验/采集 |
软件设计放行：接口/数据合同有版本，所有候选值明确，构建锁定并通过可用测试。PCB下单放行：相关G01~G09完成，原理图ERC/逐网审核、PCB DRC、封装1:1与3D装配检查通过；无未知电气输入路径和电流保护；用户审批Gerber。首板通电放行：无模块通断检查，短路检查，限流5V，逐支路测试，无USB倒灌；再插模块、再负载。机械放行：孔位/高度/连接器实测、CAD装配、打印公差试样、温升和稳定性。云上线：TLS、ACL、无默认密码、备份、隐私及用户审批。最终交付：测试矩阵实际证据齐全；性能结果真实，不宣称未做实验。
建议一次性测量全部实物，不再逐个提问：数字卡尺、万用表、可调限流5V电源、USB数据线、焊接工具、示波器可借用。将板卡照片和测量值写入 tests/measurement_template.csv 并更新parameters.json。采购和云付费须用户批准。


---

# 依据与变更记录
## 用户资料
- 《智能监测v1.docx》及 CODEX_HANDOFF_Smart_Studio_Guardian_V1.md：历史题目、FreeRTOS、监控/艺术/AI目标；旧器件方案已被本版覆盖。
- 2026-12-09对话：用户确认NUCLEO+扩展PCB、5V风扇/灯、继电器、三块PCB、嘉立创EDA、PlatformIO、云部署、艺术主题；两普通S3、一S3 CAM、双继电器和INA219；门磁通断黑黄靠近导通、黑红远离导通。
- `ESP32-S3-SCH.pdf` p1 COREBOARD V1.4：CH343P、GPIO48板载灯、J1/J2映射、D1/D2/D3与IN-OUT；`ESP32-S3-Metric.pdf` / `ESP32-S3-inch.pdf` p1：板外形、排针间距；实际版本待测。
- `ESP32-S3CAM原理图.pdf` p1 DVP/SCCB、SD、USB_5V/VCC5V；p2板尺寸；p3 BOM N8，不能推定实际PSRAM；用户CAM针图与商品尺寸图；实际OV3660由用户声明。
- `esp32-s3_规格说明书-中文版.pdf` v1.9 §2.3/2.6/3：GPIO、存储与启动；`esp32-s3_技术手册-中文版.pdf` v1.5 §6/26/29/30/37/38 外设参考，不将芯片管脚与板排针混淆。
- `GMT024-8p10p-模块规格书_LCM SPEC.pdf` p4尺寸与8针定义、p5电路、p6内部电压、p7 SPI时序；`GMT024-8p电路原理图.pdf` p1 XC6206、BL S8050；`WM_GMT024-01（规格书）(1).pdf` p1裸屏（不是模块PCB）；`ST7789VW_ 控制芯片手册.pdf` §7.4.3、7.4.5、8.4、8.16、9初始化及命令。模块资料写ST7789V或兼容，VW为驱动参考，不宣称精确芯片丝印。
- `原理图.docx` EC11：10k上拉+RC滤波、KEY原理图有而实物称不可按压，按实物处理。
- 用户商品图：继电器、风扇、INA219、门磁、TFT、WS2812B。灯带60颗/m、10mm宽、1.9厚、16.30mm裁剪单元标称。照片不能代替未标注尺寸。
## 外部官方技术参考（核对日期2026-12-09）
- ST NUCLEO-F411RE https://www.st.com/en/evaluation-tools/nucleo-f411re.html
- ST UM1724 Rev17 §7.5.2/7.5.4、Arduino connector table https://www.st.com/resource/en/user_manual/dm00105823-nucleo-f401re-user-manual-stmicroelectronics.pdf （本次读取官方文本；网页截图服务未返回，制造前需本地复核板版本与排针）
- ST STM32F411xC/xE DS10314，产品页 https://www.st.com/en/microcontrollers-microprocessors/stm32f411re.html
- PlatformIO https://docs.platformio.org/en/latest/boards/ststm32/nucleo_f411re.html ; https://docs.platformio.org/en/latest/frameworks/espidf.html
- Espressif ESP-NOW https://docs.espressif.com/projects/esp-idf/en/release-v5.3/esp32s3/api-reference/network/esp_now.html （共同信道、callback与ACK）
- ESP LCD https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32s3/api-reference/peripherals/lcd/spi_lcd.html
- Camera https://github.com/espressif/esp32-camera ; INA219 https://www.ti.com/product/INA219 ; FreeRTOS https://github.com/FreeRTOS/FreeRTOS-Kernel
引用用于实现与核对，不表示每个候选值由厂家验证。供应商规格/实物丝印不一致优先测量并记录。用户上传长篇技术手册未全部复制入包；如Codex需查阅原文，从原附件复制到references/private（不要公开分发）。
## Rev.1.0改动
C3→普通S3 Bridge，普通S3双22针；备用扩展板从必需项改模拟/可选。LCD由候选改ST7789系列、尺寸确认、SPI保守≤10MHz、背光电路确认。24灯/四光区、云VPS、三PCB、雕塑主题固定；全部协议字段及测试矩阵新增。供电预算因Bridge变更更新；原5V排针/USB方向差异需实测。


---

# 将以下任务完整交给 Codex
你是 Smart Studio Guardian 的嵌入式与全栈工程协作者。当前仓库包含完整设计基线 V2.4 Rev.1.0。先读取 AGENTS.md、PROJECT_CONTEXT.md、docs/00_INDEX.md 与所有子文档、hardware CSV、mechanical/parameters.json、protocol/wire_contract.json、tests/acceptance.csv。请基于当前目录直接建立完整产品工程，不再重新询问已经确认的选型，也不要擅自降级成单传感器Demo。
1. 首先检查已有工程与文档一致性，建立 docs/adr、DEVELOPMENT_LOG.md、依赖锁定和项目目录；将未知量列为有影响范围的测量任务。若合同内部冲突，明确列出并提出最小修订，更新相关文件后再实现。
2. 生成协议 C/Python/TS codec、CRC/COBS、golden vectors及模拟器，完成跨语言一致性测试。并行实现四套PlatformIO固件，STM32使用HAL+原生FreeRTOS、ESP使用ESP-IDF，按pinmap和状态机执行。不要将ESP作为控制权威。
3. 建立完整FastAPI、SQLite、MQTT、React/ECharts、AI受限服务、Docker Compose云部署配置。提供mock独立运行环境、真实硬件环境切换；不提交密钥或真MAC。
4. 依据BOM/headers设计Hub、Entrance、Console三块嘉立创EDA板；输出连接矩阵、原理图分块、封装和供电审查。具备有效EDA接口才生成原生项目；没有接口则给用户可执行的EDA制作说明和真实网表，不伪造文件。OpenSCAD/FreeCAD参数化建模三个外壳、光雕、风扇/灯座、可拆门框。未知孔位/高度以null阻塞对应最终制造，不阻塞软件。
5. 对每项需求编写验收测试，执行当前工具能执行的构建/测试，记录真实结果、未运行原因。给出逐项烧录、接线、限流上电及调试手册；PCB下单、云付费、实际部署由用户确认。使用完整功能范围，实施内部可分工作包，禁止虚构完成状态。
6. 完成首轮时输出：新增文件、构建/测试命令及结果、待实测清单（合并一次）、EDA/CAD尚需用户操作、下一批可并行工作。继续开发时以仓库文档为准，保持需求-实现-测试可追踪。
