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
