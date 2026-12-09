# 将以下任务完整交给 Codex
你是 Smart Studio Guardian 的嵌入式与全栈工程协作者。当前仓库包含完整设计基线 V2.4 Rev.1.0。先读取 AGENTS.md、PROJECT_CONTEXT.md、docs/00_INDEX.md 与所有子文档、hardware CSV、mechanical/parameters.json、protocol/wire_contract.json、tests/acceptance.csv。请基于当前目录直接建立完整产品工程，不再重新询问已经确认的选型，也不要擅自降级成单传感器Demo。
1. 首先检查已有工程与文档一致性，建立 docs/adr、DEVELOPMENT_LOG.md、依赖锁定和项目目录；将未知量列为有影响范围的测量任务。若合同内部冲突，明确列出并提出最小修订，更新相关文件后再实现。
2. 生成协议 C/Python/TS codec、CRC/COBS、golden vectors及模拟器，完成跨语言一致性测试。并行实现四套PlatformIO固件，STM32使用HAL+原生FreeRTOS、ESP使用ESP-IDF，按pinmap和状态机执行。不要将ESP作为控制权威。
3. 建立完整FastAPI、SQLite、MQTT、React/ECharts、AI受限服务、Docker Compose云部署配置。提供mock独立运行环境、真实硬件环境切换；不提交密钥或真MAC。
4. 依据BOM/headers设计Hub、Entrance、Console三块嘉立创EDA板；输出连接矩阵、原理图分块、封装和供电审查。具备有效EDA接口才生成原生项目；没有接口则给用户可执行的EDA制作说明和真实网表，不伪造文件。OpenSCAD/FreeCAD参数化建模三个外壳、光雕、风扇/灯座、可拆门框。未知孔位/高度以null阻塞对应最终制造，不阻塞软件。
5. 对每项需求编写验收测试，执行当前工具能执行的构建/测试，记录真实结果、未运行原因。给出逐项烧录、接线、限流上电及调试手册；PCB下单、云付费、实际部署由用户确认。使用完整功能范围，实施内部可分工作包，禁止虚构完成状态。
6. 完成首轮时输出：新增文件、构建/测试命令及结果、待实测清单（合并一次）、EDA/CAD尚需用户操作、下一批可并行工作。继续开发时以仓库文档为准，保持需求-实现-测试可追踪。
