# 五关数据与验证

地图唯一编辑源为 `levels/gravity-shift.json`。每张 16×12，边界为墙。运行 `python tools/generate_levels.py` 生成 flash 常量 `GravityLevels.cpp`。不在设备上解析 JSON。

| 字符 | 含义 |
|---|---|
| `#` / `.` | 墙 / 地面 |
| `S` / `E` | 唯一起点 / 唯一出口 |
| `o` | 核心，按地图行顺序分配 bit |
| `A` | 进入即停止的重力锚点 |
| `a b c` | 开关 1/2/3 |
| `D F G` | 门 1/2/3（E 保留给出口） |
| `!` | 危险区 |

| 关卡 | 教学 | 最优 | 参考指令 | 可达状态数 |
|---|---|---:|---|---:|
| FIRST DRIFT | 单核心、持续滑动与转角 | 6 | RDLURD | 9 |
| CORNER CURRENT | 双核心路线 | 7 | RDLURDL | 14 |
| ANCHOR POINT | 锚点停靠和离开 | 9 | RRDULDRDL | 33 |
| ENERGY CIRCUIT | 开关 1 与门 1 | 11 | RDURDLURRDL | 42 |
| CORE RESTORATION | 三核心、双开关/门、危险区 | 12 | RDURDLURURRD | 196 |

U/D/L/R 为上/下/左/右，每个字符是一条完整重力指令，两条之间必须回中立。手工关卡使用可读的实验室走廊，没有随机生成器。

`tests/gravity.cpp` BFS 状态键包含位置、核心位图、开关位图和完成状态。四方向边调用实际逐格逻辑，包含锚点、危险区和已开启门。找到第一条胜利路径得到最优指令数。随后反向遍历所有胜利状态，断言每个可达状态都能抵达胜利；最后把最优指令实际回放进 `GravityShift` 动画状态机，检查计数和评级。

Docker 构建在 PlatformIO 编译前运行该验证；任一地图无解、出现死局或参考 par 过期，构建立刻失败。
