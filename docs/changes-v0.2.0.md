# v0.2.0 文件变更清单

基准：`2ad2454`（已验收的 v0.1.0，包含睁眼 HAPPY 与微笑嘴型）。

## 修改

- `.dockerignore`：排除真实环境文件与非前端构建内容。
- `.gitignore`：允许 `.env.example`，忽略数据库、Python 缓存、真实环境文件。
- `docker-compose.yml`：echo-web / echo-api、持久化卷、健康依赖、可配置监听地址。
- `nginx.conf`：同源 API 转发、大小 / 超时限制、动态后端 DNS。
- `package.json`：版本为 0.2.0，无新增前端依赖。
- `src/App.vue`：队列、真实游戏快照、云端情绪回应、控制台、成长反馈。
- `src/style.css`：入口和成长动画。
- `vite.config.js`：开发环境 API 代理。
- `README.md`：运行、配置、安全、数据、协议、备份、验收与边界。

## 新增

- `.env.example`
- `backend/.dockerignore`
- `backend/Dockerfile`
- `backend/requirements.txt`
- `backend/setup_env.py`
- `backend/app/__init__.py`
- `backend/app/auth.py`
- `backend/app/db.py`
- `backend/app/routes.py`
- `backend/app/backup.py`
- `backend/app/services/ai_service.py`
- `backend/app/services/memory_service.py`
- `backend/app/services/affection_service.py`
- `backend/app/services/event_service.py`
- `backend/tests/test_cloud.py`
- `src/cloud/client.js`
- `src/cloud/CloudConsole.vue`
- `docs/v0.1.0.md`：旧版说明归档。
- `docs/validation-v0.2.0.md`
- `docs/changes-v0.2.0.md`

## 保持原样

`src/core/life.js`、`src/render/canvas.js`、`src/core/game.js`、`src/core/sensors.js`、原有测试与根 Dockerfile。六种表情、迷宫地图 / 碰撞、虚拟传感器均沿用基线。

真实 `.env`、数据库、备份、工作脚本、截图与构建产物不进入 Git。
