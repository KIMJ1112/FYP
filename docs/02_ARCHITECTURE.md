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
