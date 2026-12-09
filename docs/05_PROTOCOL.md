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

质量枚举固定为 `valid=0`、`warmup=1`、`stale=2`、`error=3`；质量不等于数值零。无效采样保留原始不可用标记，不把缺失值编码成正常读数。
