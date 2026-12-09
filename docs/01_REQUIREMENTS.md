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
