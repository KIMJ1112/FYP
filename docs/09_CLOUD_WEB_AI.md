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
