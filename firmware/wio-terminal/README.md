# ECHO v0.3.0 · Wio Terminal 原生固件

这是现有 ECHO 的硬件扩展。开机进入桌宠主页，LCD 本地绘制六种情绪，按五向中心进入 LIGHTBOUND。游戏、按键、动作和光线采样均可离线运行。界面使用内置小字体显示英文，操作说明见下文。

## 构建

在仓库根目录，用 Python 安装 PlatformIO Core 后构建：

```sh
python -m pip install platformio==6.1.19
pio run -d firmware/wio-terminal
```

产物位于 `firmware/wio-terminal/.pio/build/seeed_wio_terminal/`，包含 `firmware.bin` 和 `firmware.elf`。配置固定了 Atmel SAM 平台、Seeed SAMD 核心、ARM GCC、CMSIS 和两套 Seeed 库。首次构建需要下载依赖。

Windows 上，若 Seeed SDK 解包在深层目录报路径不存在，请将 `PLATFORMIO_CORE_DIR` 设为较短的可写目录后重试，例如在 PowerShell 运行 `$env:PLATFORMIO_CORE_DIR = Join-Path $env:LOCALAPPDATA 'pio'`。

Docker 构建从同一个 PlatformIO 配置生成 ARM 固件，并先运行 C++ 主机检查：

```sh
docker build --platform linux/amd64 --output type=local,dest=outputs/wio-v0.3.0 firmware/wio-terminal
```

Docker 导出的两个文件在 `outputs/wio-v0.3.0/`。这个构建不需要启动 Web Compose，也不需要 API Key。产物不提交到 Git。

## 目标和引脚

PlatformIO Board ID 为 `seeed_wio_terminal`，MCU 为 ATSAMD51P19A（ARM Cortex-M4F，120 MHz）。应用可用 Flash 496 KiB，SRAM 192 KiB。2.4 英寸 LCD 按横屏 320×240 RGB565 工作。 [PlatformIO 板卡说明](https://docs.platformio.org/en/latest/boards/atmelsam/seeed_wio_terminal.html) · [Seeed 板卡规格](https://wiki.seeedstudio.com/Wio-Terminal-Getting-Started/)

| 硬件 | 驱动 / 板卡引脚 | 用途 |
|---|---|---|
| ILI9341 TFT | Seeed `TFT_eSPI`，`LCD_SPI`（SPI3），MISO/MOSI/SCK/CS 为 PB18/PB19/PB20/PB21 | 横屏 rotation 3，RGB565。D/C 为 PC06，RESET 为 PC07，背光 PC05，高电平点亮。 |
| LIS3DHTR | Seeed `LIS3DHTR<TwoWire>`，板载 `Wire1`，SDA PA13，SCL PA12 | I²C，WHO_AM_I 为 0x33，探测 0x18/0x19，±2 g，50 Hz。 |
| 后置光线传感器 | `WIO_LIGHT`（Arduino A13 / 板卡逻辑引脚 27 / PD01） | 10 位 ADC。传感器在背面 microSD 槽上方。 |
| 顶部 A/B/C | `WIO_KEY_A/B/C`，PC26/27/28 | 上拉，按下为低。 |
| 五向开关 | `WIO_5S_UP/DOWN/LEFT/PRESS`，PD20/PD08/PD12/PD10 | 上拉，按下为低。右拨预留。 |
| 串口 | USB CDC `Serial` | 115200，回车发送。 |
| Wi-Fi | 板载 RTL8720DN，通信接口预留 | 当前固件显示 LOCAL / OFFLINE。 |

固件以板卡宏访问引脚，映射可在 `src/hal/WioHAL.cpp` 的 `Pins` 中调整。 [Seeed 板卡定义](https://github.com/Seeed-Studio/ArduinoCore-samd/tree/master/variants/wio_terminal) · [LCD](https://wiki.seeedstudio.com/Wio-Terminal-LCD-Basic/) · [IMU](https://wiki.seeedstudio.com/Wio-Terminal-IMU-Basic/) · [光线](https://wiki.seeedstudio.com/Wio-Terminal-Light/) · [顶部按钮](https://wiki.seeedstudio.com/Wio-Terminal-Buttons/) · [五向开关](https://wiki.seeedstudio.com/Wio-Terminal-Switch/)

## 烧录

1. 用支持数据传输的 USB-C 线连接 Wio Terminal。运行 `pio device list` 找到对应串口。
2. 在仓库根目录执行 `pio run -d firmware/wio-terminal -t upload`。有多个串口时追加 `--upload-port COMx`（Windows）或实际设备路径。
3. 自动进入 bootloader 失败时，按 Seeed 指南连续快速拨动电源开关两次。蓝灯开始呼吸后重新识别串口，再上传。PlatformIO 使用板卡配置的 `sam-ba`，应用地址 `0x4000`。 [Seeed bootloader 说明](https://wiki.seeedstudio.com/Wio-Terminal-Getting-Started/#enter-bootloader)
4. 上传后应直接显示 ECHO。先运行下面的 LCD、光照和加速度诊断，再进入游戏。

`.bin` 是原始应用映像，`.elf` 含目标与符号信息。UF2 盘需要 UF2 格式，请使用上面的 PlatformIO 上传流程。

## 初次游玩和校准

1. **开机平放**。屏幕朝上、保持水平约一秒。固件会自动采集零点，桌宠仍可互动。若读数不稳定，进入 Games → Calibrate sensors，按中心重采。
2. **标定右与下**。首次选择 LIGHTBOUND 会打开校准界面。分别让屏幕右边、下边降低约 20–40°，每次按中心确认并保持姿态直到下一提示。固件根据两次实测选轴和符号，拒绝重复用轴或幅度不足的样本。此后向任一边倾斜即朝屏幕对应方向移动。
3. **记录亮与暗**。先露出背面传感器按中心，后遮住它按中心。两次 ADC 平均值需相差至少 40。若差距不足，移到更稳定或更亮的环境，再采一次。根据这两个参考值归一化到 0–1000，低于 350 判暗，高于 550 判亮。该数值为相对亮度，不是 lux。
4. **回正再起步**。开始或继续游戏后，先把屏幕回到中立姿态再倾斜。移动每格至少 420 ms。死区、方向滞回及 90 ms 稳定判定可在 `include/Config.h` 调整。遮住传感器才能穿过暗门，穿过后可松开。

校准参数和最近八局的结束记录保存在运行时 RAM，重启后重新校准并开始新记录。零点采样、滤波、按钮消抖均按时间推进，不等待串口就绪。

| 输入 | 行为 |
|---|---|
| 五向上 / 下 | 循环浏览菜单 |
| 五向中心 | 游戏菜单、确认、校准采样、暂停或继续 |
| 五向左 | 返回。游戏中先暂停，在暂停页再按左退出本局 |
| A | 在主页互动并轮换六种情绪，可验收眼睛和嘴型 |
| B | 返回主页。进行中的游戏记作退出。 |
| C | 主页打开设备状态，游戏内重开，胜利后回到游戏说明页 |

地图、墙、移动间隔、两道暗门、暗门内恢复光照后退回入口格、计时和出口判定均来自 v0.2.0。进入暗门后从另一侧离开才算一次穿越。最短路线 62 步。通关后显示成绩并记录，5 秒后回到 HAPPY；也可按中心或 B 提前返回。断网不会阻止游戏。

## 串口诊断

```sh
pio device monitor -d firmware/wio-terminal --baud 115200
```

| 命令 | 输出或动作 |
|---|---|
| `help` | 命令列表 |
| `status` | 固件、LCD、网络、情绪、校准进度、传感器和最近一局 |
| `test lcd` | 设备屏幕显示五色块，B 返回主页 |
| `test accel` | 约 4 秒的原始 g、校准后的屏幕 X/Y、方向，每 250 ms 一组 |
| `test light` | 约 4 秒的 ADC、归一化值、亮暗参考和状态 |
| `calibrate` | LCD 打开完整校准流程 |

## 架构

- `src/core` 包含与 Arduino 无关的游戏、情绪和传感器判定。用固定容量 RAM 日志记录胜利和退出。
- `src/hal` 包含 Wio 输入采样、按键消抖、RGB565 LCD 绘制。眼睛用约 41.6 KiB 的 192×111 局部缓冲，背景只在换页时整屏刷新。游戏画面平时只更改受影响的格子和状态栏。
- `src/main.cpp` 处理页面、时间和串口，`include/CloudClient.h` 定义 Wi-Fi、设备身份、状态、好感度、AI 回复和游戏上传接口。当前实现只返回离线状态，后续阶段需另行设计设备认证、幂等 ID 和持久队列。现有 Web Session、CSRF、API 与生产服务不受固件构建影响。

本次的验证范围见 [v0.3.0 开发和验收记录](../../docs/v0.3.0-wio-terminal.md)。
