# 设备配对、成绩与云端档案

v0.4.3 的 2002 端口、手动联网和现场验收请使用 [联网演示与验收](V0.4.3_CLOUD_CONNECT.md)。下文记录原始 API 与 v0.4.0 固件操作。

所有设备请求均使用 HTTPS，服务端令牌仅保存 SHA-256；固件通过 `WiFiClientSecure.setCACert` 验证配置的根 CA，禁止空 CA、HTTP、跳转与关闭验证。TLS 由匹配的 RTL8720 eRPC 固件执行，证书错误/主机名不匹配/过期的拒绝行为仍需实体负向测试。

现有 Session/CSRF 不变。仅 `/api/device/*` 使用独立 Bearer 认证；配对消费端点在此命名空间中公开，但受每 IP 五分钟 8 次限制，其他设备请求每设备每分钟 60 次、每 IP 每分钟 120 次。登录会话不能替代设备令牌，设备令牌不能访问管理端点。

## 配对步骤

1. 登录 Web，进入游戏收藏馆设备区，生成 5 分钟有效、仅使用一次的 12 位十六进制配对码。
2. microSD 根目录建立 `echo-cloud.json`：`{"ssid":"你的2.4G网络","password":"无线密码","host":"echo.example.com"}`。host 只包含 DNS 主机名，不带协议、路径或端口；固定 TLS 443。把该域名证书链所对应的可信根 CA PEM 写入 `echo-ca.pem`（小于 4096 字节）。这些私人文件不要提交 Git。
3. 在设备桌宠主页，串口 115200 输入 `pair ABCDEF123456`。首次调用可能只是启动 Wi-Fi 连接；稍后用相同码重试。成功后令牌写入 SD，串口不打印令牌。
4. 设备每 30 秒在主页发送心跳并同步一条成绩。`sync` 可在主页手动触发。进入游戏后不运行网络请求。
5. 在 Web 可撤销设备授权；随后设备请求返回 401，待同步成绩保留。重新配对获得新令牌后继续重试。

配对响应丢失或令牌写入失败时，重新生成配对码再配对。重配同一 SAMD51 身份会轮换旧令牌，不删除成绩。

## HTTPS 代理

默认只接受 `request.is_secure`。如果 TLS 在可信入口终止，配置 `DEVICE_TRUSTED_PROXY_IPS` 为直接连接 Flask 的固定代理 IP（逗号分隔），并确保该入口**覆盖** `X-Forwarded-Proto`、阻止外部直接访问后端。只对白名单来源的精确 `https` 头认可。不能填不受控来源或让入口原样转发客户端头。默认空白，不会自动信任任意代理头。

仓库已有 Nginx 作为 HTTP 内部服务，其 `$scheme` 会是 http；未来上线设备接口时，必须由部署者明确配置受信 TLS 入口和内部代理协议传递。本次没有修改生产 Compose、Nginx 或实际部署。

## API

| 方法与路径 | 身份 | 作用 |
|---|---|---|
| POST `/api/devices/pairing-code` | Session + CSRF | 生成一次性码 |
| GET `/api/devices` | Session | 设备列表；90 秒真实心跳窗口计算在线 |
| POST `/api/devices/{device_id}/revoke` | Session + CSRF | 撤销令牌 |
| GET `/api/games/catalog` | Session | 统一收藏目录、五关聚合进度、40 条成绩和最近完整游戏 |
| POST `/api/device/pair` | 一次性码 | `{code,device_id,name,firmware_version}` → `{device_id,token}` |
| POST `/api/device/heartbeat` | Bearer | `{pending_events,firmware_version}` → 服务器时间与原有好感度快照 |
| POST `/api/device/events` | Bearer | 上传一条 GRAVITY SHIFT 关卡成绩 |

成绩字段（必须完整、拒绝未知字段）：

```json
{
  "event_id": "wio-identity-epoch-sequence",
  "campaign_id": "wio-identity-epoch-run-1",
  "game_id": "GRAVITY_SHIFT",
  "level_id": 1,
  "status": "COMPLETE",
  "instructions": 6,
  "moved_cells": 45,
  "cores": 1,
  "hazards": 0,
  "duration_ms": 18000,
  "rating": 3,
  "completed_at": null,
  "firmware_version": "0.4.0"
}
```

`event_id` 全局唯一。内容相同的重试返回 200/`duplicate:true`，不同内容复用同一 ID 返回 409。完成确认必须同时包含 `success:true` 和匹配的 event_id，固件才把队首移除并保存。网络失败、401、429、409、畸形响应均保留队列。

本地从第一关开始会建立新 `campaign_id`，重置本关不建立新轮次；同一轮可重玩已解锁关卡。后端以同设备同轮五个不同关卡的首次实际记录形成完整成绩；到齐顺序不限，之后的重复关卡仍保存历史但不重复结算。新一轮必须再完成五关才有重复通关奖励。单关不写好感度账本，完整轮次复用 `affection_service.award` 和 `game_sessions`。每日重复奖励与 LIGHTBOUND 共用 `daily_win` 上限，首胜按游戏分别认定。

时间未知时明确发送 null。后端 `time_source=received` 表示时间来自同步接收，前端标为“同步于”；设备提供合法时区时间则为 `device`。设备端有效游戏耗时始终来自单调计时，不受断网时长影响。

完整五关写入现有 `memories`：实际核心总数、指令、耗时、最低关卡评级及记录时刻。返回本地规则生成的简短中文回应（`source:preset`）；此上传不额外调用豆包。之后已有聊天自然获得该真实成长记忆。没有逐移动 AI 请求，也不伪称预设回应是模型生成。

LIGHTBOUND 的设备通关和中途返回也进入同一持久化队列，经 `POST /api/device/lightbound` 使用设备身份上传，复用原 Web 事件校验和结算服务；不改动原游戏机制。Web LIGHTBOUND 仍走原 `/api/events`。两款游戏共享设备认证、离线队列、游戏历史、好感度与成长记忆。
