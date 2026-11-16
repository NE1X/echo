# ECHO — AI Digital Life Experiment v0.1.0

浏览器里的 Wio Terminal 风格终端：320×240 Canvas、数字伙伴 LIFE MODE，以及体感迷宫 LIGHTBOUND。Vue 3 + Vite + JavaScript，无后端。

**所有回应均为本地台词模板。游戏经历只保存在当前页面的内存中，刷新或关闭页面即清除，不是真实 AI 对话或长期记忆。** 不需要 API Key。

## 启动

安装并启动 Docker Desktop，确认 Linux 容器引擎运行。在项目根目录执行：

```sh
docker compose up --build
```

访问 **http://localhost:8080**。后台运行可用 `docker compose up --build -d`，停止用 `docker compose down`。

本机 Docker Hub 连接超时，因此默认使用 `public.ecr.aws/docker/library/` 下的 Node 和 Nginx 镜像路径；已实际完成构建。可通过构建参数 `NODE_IMAGE` / `NGINX_IMAGE` 改为其他来源。项目不会修改你的 Docker 全局配置。

## 本地开发

Node.js 22.12+，pnpm 11.25.0：

```sh
npm install -g pnpm@11.25.0
pnpm install --frozen-lockfile
pnpm dev --port 8080
pnpm build
pnpm test
```

`pnpm-lock.yaml` 固定依赖；`pnpm-workspace.yaml` 仅允许 esbuild 的安装脚本。生产环境使用 Nginx 提供构建后的静态文件。

## 操作与完整流程

首次载入约 8.5 秒：黑屏 → 眼睛渐现与睁开 → “……这里是哪里？” → “我能感觉到你。” → 陪伴状态。每次页面重新载入都是一次新的会话与唤醒。

按 Enter 打开菜单，通过摇杆或方向键选择 LIGHTBOUND，再确认查看教程并开始。也可点击“探索光影迷宫”。手机使用虚拟摇杆与“按住遮光”按钮，支持多点同时操作；游戏中底部固定显示操作区，进入游戏时自动滚动到屏幕。

| 按键    | 功能                                       |
| ------- | ------------------------------------------ |
| ↑ ↓ ← → | 模拟倾斜，驱动视线；游戏中移动；菜单中选择 |
| Space   | 按住遮光，松开恢复光照                     |
| Enter   | 菜单 / 确认 / 游戏暂停与继续 / 胜利后返回  |
| Esc     | 返回；游戏中先暂停，再按一次返回桌宠       |
| R       | 游戏、暂停、胜利或教程中重新开始本局       |
| D       | 显示 / 隐藏实时调试面板                    |

游戏时切换到其他窗口或页面会自动暂停并释放输入，避免角色持续移动或遮光键卡住。已处理的快捷键会阻止页面滚动；Ctrl / Alt / Meta 组合键不拦截。

## LIFE MODE

- 六种情绪：CALM 平静、HAPPY 开心、CURIOUS 好奇、ANGRY 生气、SLEEPY 困倦、SURPRISED 惊讶。
- 每种都有独立颜色、眼形和本地台词；形态通过连续插值过渡，叠加呼吸、随机眨眼、随机视线和倾斜跟随。侧面“情绪频谱”可手动体验六种情绪。
- 持续暗光约 5 秒后逐渐困倦；约 1.1 秒内快速左右或上下反向三次会触发惊讶；75 秒没有操作会睡眠，再次交互唤醒。
- 本局返回时根据实际结果、耗时、移动步数与暗门穿越记录生成回应。未通关或未穿门时不会声称成功。

## LIGHTBOUND

- 固定 16×12 地图，每格 20px。边界墙上方与下方放置 HUD，逻辑画布始终为 320×240。
- 左上方 ECHO 出生处是起点；青色嵌套门框是出口；紫色栅栏为暗门。路线含岔路，最短路线 62 步，需要穿过两道暗门。
- 方向键或触屏摇杆每 0.42 秒移动一格；墙壁阻挡，成功移动才计入步数；不使用物理引擎。
- 环境光在 850 与 25 之间平滑变化，低于 250 开启暗门，高于 350 关闭。按住 Space 或触屏遮光按钮约 0.15 秒即可进入 DARK。地图的可通行性直接读取同一个传感器状态。
- 站在暗门内时恢复光照，会退回进入前的安全格。**从门另一侧离开才计为穿越成功**，进入后原路退出不计。
- 到达出口即停止计时，显示胜利动画；可重新开始、查看本局成绩或返回桌宠。没有时间限制，30–60 秒为体验目标。
- 游戏经历为最近一次已结束游戏的不可变快照。重新开始清空当前游戏数据；刷新页面清除所有记录。未结束游戏不提供虚假的成绩。

## 传感器与调试

`src/core/sensors.js` 为独立虚拟硬件模块，统一键盘与触摸输入，维护三轴加速度（g）、光照数值、LIGHT / DARK 状态、按钮、摇杆和晃动信号。

调试面板显示实际模式 / 页面、情绪、X/Y/Z、光照、玩家网格坐标、关卡、计时、步数、按钮、摇杆，以及 `LOCAL / OFFLINE SIMULATION`。Z 轴根据归一化重力矢量计算；本版本没有读取真实设备传感器，也不需要联网请求。

## 目录 / 文件变更

```text
echo/
├─ src/
│  ├─ App.vue               # 页面、模式切换与键盘 / 触屏输入
│  ├─ main.js               # Vue 入口
│  ├─ style.css             # 设备外壳、响应式界面
│  ├─ core/
│  │  ├─ sensors.js         # 独立虚拟传感器
│  │  ├─ life.js            # 唤醒、情绪、生命动画状态
│  │  └─ game.js            # 网格地图、碰撞、暗门、会话成绩
│  └─ render/canvas.js      # 320×240 连续绘制
├─ tests/core.test.js       # 核心逻辑测试
├─ index.html
├─ vite.config.js
├─ package.json
├─ pnpm-lock.yaml
├─ pnpm-workspace.yaml
├─ Dockerfile              # Node 构建 → Nginx 静态服务
├─ docker-compose.yml      # 本地 8080 端口
├─ nginx.conf
├─ .dockerignore
├─ .gitignore
└─ README.md
```

`work/`、`outputs/`、`node_modules/` 与 `dist/` 均不纳入 Git。源代码不依赖截图、远程字体、图片或其他外部资源。

## GitHub

远端：`https://github.com/NE1X/echo`，检查时为私有空仓库，无已有分支或代码。本地分支：`feature/v0.1.0-browser-simulator`。未推送、未创建远端分支、未修改 main，未创建或合并 PR。

建议 Commit：`feat: implement ECHO v0.1.0 browser simulator and LIGHTBOUND`

建议 Draft PR 标题：`ECHO v0.1.0: digital life simulator and LIGHTBOUND`

建议 PR 正文：

> 新增可由 Docker Compose 启动的 320×240 浏览器终端，实现 ECHO 首次唤醒、六种情绪、虚拟传感器，以及必须通过遮光暗门的 LIGHTBOUND 迷宫。胜利或中途退出后，桌宠按本局真实数据生成本地模板回应；记录仅保留在页面会话中。验证内容见下。

空仓库尚无 main，首次推送前需先确定基线提交与 PR 的目标分支。本地修改保持未提交，便于审阅。

## 范围与体验验收

本版本没有真实 AI、后端、数据库、长期记忆、好感度、第二款游戏、真实固件或云端部署。没有在 Wio Terminal 或 Wokwi 上测试。

请亲自体验：唤醒节奏、六种眼形与动画、快速反向晃动、暗光困倦与待机睡眠、迷宫难度与移动速度、手机同时倾斜和遮光、返回桌宠的本局回应。这些体验仍需真实使用者验收。

## 实际验证记录

- `pnpm build`：通过，Vue / Vite 生产静态文件构建成功。
- `pnpm test`：7 项通过，包括无明亮通关路线、暗光完整通关、关闭暗门安全回退、暂停 / 重置、传感器、情绪与真实回应。
- Edge 浏览器基本流程：首次唤醒、六种情绪选择、菜单 / 教程、方向键与 Space 完成 62 步 / 两道暗门通关、成绩页、返回桌宠显示真实步数、R 重置均通过，无页面运行异常。
- 手机 390px 视口：无横向溢出，Canvas 显示比例为 4:3；触摸手感仍需用户体验。
- `docker compose up --build -d`：实际构建并启动成功；容器状态为 `healthy`，8080 端口 HTTP 200，Nginx 1.28.3 配置检查通过。Docker Hub 下载曾超时，切换项目默认镜像路径至 Public ECR 后完成标准命令验证。
- 容器提供的生产页面：Edge 手机视口双点触摸同时移动与遮光、释放后恢复 LIGHT、R 重置、返回桌宠显示“还没有出发”均通过，无页面运行异常。屏幕与底部操作区可同时看见。测试为浏览器触摸模拟，不代表实体手机测试。
