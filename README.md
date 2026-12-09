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
