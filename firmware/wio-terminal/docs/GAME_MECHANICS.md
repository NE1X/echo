# 规则与状态机

`GravityShift` 不依赖 Arduino、LCD 或网络。`gravityStep` 是唯一逐格规则入口，运行时与 BFS 求解器共用，避免验证模型与实际玩法不一致。

顺序为：检查边界/墙/门 → 进入一格 → 收集核心 → 置位开关 → 锚点停止或危险区回起点 → 检查出口。关闭的出口可以经过，但不通关；危险区结束本条指令。门状态由开关位图派生。每次新方向只在 PLAYING 接受，MOVING 中丢弃方向请求；中立重装也必须在 PLAYING 观察到。

运行时每 80ms 走一格，不因卡顿一次跳过多格；渲染最多每 40ms 刷新一次。暂停/传感器故障不累计游戏耗时，恢复后重新等待中立。传感器故障会暂停当前滑动，A 可显式切换按键备用控制，中心仅在校准有效时恢复。

状态路径：

```text
HOME → GAME_SELECT → LEVEL_SELECT → LEVEL_INTRO
 → PLAYING ↔ MOVING → LEVEL_COMPLETE → LEVEL_INTRO
                         └第5关→ GAME_COMPLETE → HOME
PLAYING/MOVING → PAUSED → 恢复原状态 / LEVEL_SELECT
PLAYING/MOVING → SENSOR_ERROR → 恢复原状态 / LEVEL_SELECT
```

顶层 HOME/GAME_SELECT 复用原 Application 屏幕；游戏内部有单一 `GravityState`，`active` 仅表示当前游戏拥有屏幕。B 在运动或待机时暂停；暂停中 B 返回关卡选择；关卡选择中 B/左返回桌宠；结果中 B 返回桌宠。C 持续按下至少 1000ms 重开本关，一次长按只重开一次。

计分记录指令数、移动格数（危险格也计一次）、危险区次数、有效游戏毫秒数、已收集核心数和评级。时间由设备单调计时获得；设备没有可信实时时钟时发送 `completed_at: null`，后端以接收时间展示同步记录，不伪造设备时刻。
