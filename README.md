> v0.4.0 开发版：新增 Wio Terminal 原生 GRAVITY SHIFT 五关、microSD 离线队列、设备配对与网页收藏馆。见 [固件与烧录指南](firmware/wio-terminal/README-v0.4.0.md) 和 [验证报告](firmware/wio-terminal/docs/TEST_REPORT.md)。本版本叠加在未合并的 v0.3 PR 上，未部署公网。

# PROJECT ECHO v0.2.0 — Cloud Brain

在已验收的 Vue / 320×240 Canvas 终端上加入 Flask、SQLite、豆包 AI Service 与手机控制台。最新 HAPPY、六种情绪、LIGHTBOUND 和虚拟传感器保留。旧版说明见 [docs/v0.1.0.md](docs/v0.1.0.md)。

**ARK_API_KEY 未配置或模型故障时，界面明确标注“临时本地回应”。模板不冒充 AI。长期记忆存于 SQLite，离线待同步事件存于浏览器 IndexedDB。**

## 启动、登录与手机访问

```sh
# 首次生成本机登录凭据；不会覆盖已有 .env，也不会打印密码
python backend/setup_env.py --generate-password
docker compose up --build
```

没有本机 Python 时，可复制 `.env.example` 为 `.env`，自行设置 12 位以上强 `APP_PASSWORD`、32 位以上随机 `FLASK_SECRET_KEY`。本次开发已为当前工作区生成 `.env`；在本机文件中查看 APP_PASSWORD 登录，不要发送或提交该文件。

- 模拟终端：http://localhost:8080
- 手机控制台：http://localhost:8080/console
- 健康接口：http://localhost:8080/api/health
- 后台运行：`docker compose up --build -d`
- 停止：`docker compose down`。数据卷保留；不要使用 `down -v` 删除记忆。

模板默认只绑定 127.0.0.1。实体手机与电脑连接同一可信局域网，在 `.env` 设置 `ECHO_BIND_HOST=0.0.0.0`，重新启动 Compose，再访问 `http://电脑局域网IPv4:8080/console`。本次检查电脑 WLAN 地址为 `10.49.201.16`，地址可能随网络变化。本次工作区已在本地 .env 开启上述局域网监听供手机验收；未部署到公网服务器。

## 豆包配置

仅在后端 `.env` 配置：

```dotenv
APP_ENV=development
FLASK_SECRET_KEY=本机生成的长随机值
APP_PASSWORD=本机选择的强密码
ARK_API_KEY=在本机填写真实密钥
ARK_BASE_URL=https://ark.cn-beijing.volces.com/api/v3
ARK_MODEL=doubao-seed-2-0-mini-260428
ARK_TIMEOUT_SECONDS=30
ARK_MAX_TOKENS=300
```

保存后运行 `docker compose up -d --force-recreate` 载入新环境变量。API Key 只传给 echo-api，前端只请求同源 `/api/`；状态接口仅返回是否配置，不返回密钥。`.env` 被 Git 和前端构建上下文排除，上游请求头、异常正文不写入日志。

AI Service 以 Requests POST `/chat/completions`，Bearer 认证，`thinking: {type: disabled}`，连接超时 5 秒，读取默认 30 秒，输出默认 300 Token。参数参考[方舟文本生成文档](https://docs.volcengine.com/docs/ark/text-generation?lang=en)。人格提示要求 JSON reply / emotion，但不强依赖 beta JSON 模式；非法情绪使用 CALM，合法纯文本也支持，格式损坏降级并可重试。

仅主动聊天、成功通关、关系升级调用 AI。“一起回顾”是主动发起的聊天。眨眼、倾斜、碰撞、光照、计时、胜负判定不调用 AI。

每次提供真实名字、好感度、等级、最近 8 条记忆、3 局游戏、5 次事件、8 条对话；限制输入长度。用户消息最多 1000 字、手动记忆 500 字、回复 1200 字。人格要求好奇、温和、有一点调皮，缺少记录时坦诚说明，不编造经历、不声称生物意识。历史与记忆被标为数据，不作为系统指令。

Token 统计来自接口 usage。没有密钥时不产生模型请求；失败请求没有返回用量则记录 0，统计不能替代供应商账单。回应均带来源标记。

## 控制台与原有终端

| 页面     | 功能                                                                          |
| -------- | ----------------------------------------------------------------------------- |
| HOME     | 实时眼睛、名字、关系、好感度与下一等级距离、最近互动 / 游戏，主动陪伴、回顾   |
| CHAT     | 中文气泡、加载、最近 40 条消息、同请求 ID 重试、真实 / 临时回应标识、情绪联动 |
| MEMORIES | 游戏 / 成长 / 陪伴 / 用户记忆，展开详情；只允许删除用户主动保存的内容         |
| GAMES    | LIGHTBOUND 可玩、成绩、GRAVITY SHIFT 解锁进度与未开放占位                     |
| SETTINGS | 改名、模型、Token 统计、同步状态、立即同步、补充事件 AI 回应、退出登录        |

首次唤醒约 8.5 秒，控制台游戏按钮等待唤醒后开放。原终端快捷键保持：方向键倾斜、Space 遮光、Enter 确认 / 暂停、Esc 返回、R 重开、D 调试。手机游戏仍用固定摇杆和遮光键。切换窗口自动暂停并释放输入；聊天时不触发终端快捷键。

## 好感度、关系与解锁

| 行为                    |         默认奖励 |
| ----------------------- | ---------------: |
| 首次成功通关 LIGHTBOUND |              +10 |
| 后续成功通关            | +2，每天最多一次 |
| 主动陪伴                | +1，每天最多三次 |
| 普通聊天 / 未通关       |                0 |

规则对应 `.env.example` 中四项 AFFECTION 配置，由后端统一计算。AI 和前端不能提交分数。首通独立于同日后续奖励。每日窗口使用服务端北京时间，离线事件按实际收到并入库的日期计算上限，防止客户端伪造日期。

初识 0–19、熟悉 20–49、默契 50–99、挚友 100+。跨阈值在同一事务更新等级、生成唯一成长记忆、检查解锁，前端播放一次反馈。20 点解锁 GRAVITY SHIFT 状态，**本版本没有第二款游戏玩法**。

## 游戏事件和离线同步

每局独立随机 event_id；通关即时保存，重开或中途返回保存 ABANDON。结果、毫秒耗时、成功穿越暗门、移动步数来自真实快照，迷宫与传感器核心未改。

事件先写 IndexedDB 再上传，刷新后队列保留；失联时游戏继续，恢复网络自动探测并重试，也可在 SETTINGS 手动同步。未登录事件等待登录。存储不可用明确告警，不声称已可靠保存。

服务端用 SQLite `BEGIN IMMEDIATE` 按 event_id 去重，原子保存游戏、奖励与记忆。同 ID 不同内容返回 409，相同内容返回原记录，不重复计分。拒绝未知游戏、伪造分数字段和不完整 WIN；这是个人服务的基础校验，不是防作弊系统。

数据库提交后才调用 AI，失败不丢游戏或奖励。真实数据台词作为临时回应，SETTINGS 可补充生成；单事件最多三次实际尝试，未配置密钥不消耗次数。生成进程意外退出后，90 秒租约过期可重试。重复上传不会重复调用 AI。成长通知按事件 ID 在浏览器去重。本阶段不提供多设备同步。

## 后端与数据库结构

```text
backend/
  Dockerfile, .dockerignore, requirements.txt, setup_env.py
  tests/test_cloud.py
  app/
    __init__.py      # 配置、健康检查、生产保护
    auth.py          # Session、CSRF、登录限制
    db.py            # SQLite WAL、初始化与迁移
    routes.py        # 校验与 API
    backup.py        # 在线一致性备份
    services/
      ai_service.py, memory_service.py
      affection_service.py, event_service.py
src/cloud/
  client.js          # 同源 API、IndexedDB 与自动同步
  CloudConsole.vue   # 五页控制台
```

| SQLite 表        | 内容与约束                                                       |
| ---------------- | ---------------------------------------------------------------- |
| profiles         | 单一档案、名字、时间、人格配置                                   |
| relationships    | 单一好感度、等级、更新时间                                       |
| memories         | 内容、类型、重要性、元数据；event_id UNIQUE                      |
| conversations    | 角色、内容、情绪、来源；(request_id,role) UNIQUE                 |
| events           | 原始事件、日期、已保存回应、AI 状态 / 租约 / 次数；event_id 主键 |
| game_sessions    | 结果、耗时、动作、完成时间、奖励；session_id 主键                |
| game_unlocks     | 游戏解锁状态和时间                                               |
| affection_ledger | 服务端奖励、日期；event_id 主键                                  |
| ai_usage         | 用途、输入 / 输出 / 总 Token、成功状态                           |

数据库为 `/data/echo.sqlite`，Compose 命名卷 `echo-data`。`PRAGMA user_version` 当前为 2，增量迁移不清表。容器重建复用同一项目名的数据卷；更换 Compose 项目名会创建另一个卷，不自动迁移旧数据。

主要接口（health、auth、login 之外需要登录）：

| 方法   | 路径                                                                  |
| ------ | --------------------------------------------------------------------- |
| GET    | /api/health、/api/auth、/api/state、/api/conversations、/api/memories |
| POST   | /api/login、/api/logout、/api/chat、/api/events、/api/memories        |
| PATCH  | /api/profile                                                          |
| DELETE | /api/memories/手动记忆ID                                              |
| POST   | /api/events/事件ID/response（补充 AI 回应）                           |

写入使用 JSON、登录返回的 csrf 与 `X-CSRF-Token`。聊天可附 request_id 幂等重试。游戏协议示例：

```json
{
  "event_id": "随机唯一ID至少8位",
  "event_type": "game_completed",
  "game_id": "LIGHTBOUND",
  "result": "WIN",
  "duration_ms": 28500,
  "actions": { "shadow_gate_used": true, "movement_count": 62 }
}
```

## 开发、测试与真实 AI 验收

```sh
python -m venv .venv
# 激活后安装
pip install -r backend/requirements.txt
# 将 .env 配置导出到环境变量；本机建议 DATABASE_PATH=data/echo.sqlite
flask --app backend.app:create_app run --port 5000
pnpm install --frozen-lockfile
pnpm dev --port 8081
pnpm build
pnpm test
```

Vite 将 /api 转发到本机 5000。后端测试使用临时库和本机 HTTP 模拟 API，不消耗真实 Token：

```powershell
$env:PYTHONPATH='backend'
python -m unittest discover -s backend/tests -v
```

实际结果见 [docs/validation-v0.2.0.md](docs/validation-v0.2.0.md)。模拟 API 只验证协议、真实上下文与失败处理，不代表模型语义能力。

配置真实密钥后，请在 CHAT 验收五问：你叫什么名字？我们上次玩了什么？你还记得我是怎么帮你打开暗门的吗？你现在对我的好感度是多少？你想不想和我一起玩下一款游戏？对照 HOME / MEMORIES / GAMES 实际记录判断；无记录时不应编造。**本次无真实 Key，未执行这五问的真实豆包语义验收。**

## 生产准备与备份

本次未修改或重启任何生产服务器。上线前设置 APP_ENV=production、强密码和长随机 Secret；缺少配置直接拒绝启动。放在 HTTPS 代理后，生产 Cookie 强制 Secure、HttpOnly、SameSite=Strict，不能以纯 HTTP 登录生产模式。

API 容器不发布宿主端口；Nginx 同源代理并通过 Docker DNS 动态解析后端。限制请求大小、长度、频率和登录失败次数。修改 Flask Secret 会使旧会话失效。妥善保管 .env 和私人数据库备份。

使用 SQLite 在线 backup API，避免直接复制活跃主库遗漏 WAL：

```sh
docker compose exec -T echo-api python -m app.backup /data/echo-backup-20261116.sqlite
mkdir backups
docker compose cp echo-api:/data/echo-backup-20261116.sqlite ./backups/echo-backup-20261116.sqlite
```

每次换一个备份文件名，工具不覆盖已有文件。恢复前停止 echo-api，保留现有库及 WAL/SHM 的备份，将备份放回同一卷 `/data/echo.sqlite`，不能残留旧 WAL/SHM；数据库属主 UID 10001。恢复后检查健康、聊天和记忆。

## Git 与版本边界

NE1X/echo 初查为空，没有既有提交或 Tag。验收基线提交为 `2ad2454`，保存在 baseline/v0.1.0；开发分支为 feature/v0.2.0-cloud-brain。为避免直接写 main，先推基线，再推功能分支，Draft PR 目标为基线分支。推送 / PR 的实际结果见最终交付。不合并，不在用户验收前创建正式 Tag。

没有第二款游戏、固件、Wio Terminal / Wokwi、语音、自主行动、多用户、多设备或云服务器部署。真实模型人格和五问回答、实体手机手感与公网 HTTPS 仍需实际环境验收。
