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
