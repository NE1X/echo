# Wio Terminal 硬件与存储

目标 `seeed_wio_terminal`，ATSAMD51P19A，120MHz Cortex-M4F；可用 SRAM 192KiB，应用 Flash 496KiB。RGB565 LCD 横屏 320×240。硬件继续使用 v0.3 的 Seeed 引脚宏，不引入 ESP32 GPIO。

| 外设 | 接口 |
|---|---|
| LCD | Seeed GFX/TFT_eSPI，rotation 3，`LCD_BACKLIGHT` |
| LIS3DHTR | `Wire1`，探测 0x18/0x19，WHO_AM_I 0x33，50Hz、±2g |
| 光线 | `WIO_LIGHT`，10bit ADC；记录暴露/遮挡参考而非假定 lux |
| 五向 | `WIO_5S_UP/DOWN/LEFT/RIGHT/PRESS`，INPUT_PULLUP，25ms 消抖 |
| 顶部 A/B/C | `WIO_KEY_A/B/C`，同上；C 长按 1000ms |
| microSD | `SD.begin(SDCARD_SS_PIN, SDCARD_SPI)`，Seeed Arduino FS |
| 无线 | RTL8720DN，Seeed rpcWiFi/rpcUnified；需匹配 eRPC 无线固件 |

首次使用在 Games → Calibrate sensors 中完成平放、向右、向后、暴露光照、遮光五步。实际轴和符号由采样确定；0.23g 进入、0.15g 释放，90ms 方向稳定处理。传感器 20ms 采样，200ms 无有效加速度视为故障。GRAVITY SHIFT 不使用光照控制机关，LIGHTBOUND 光照规则原样保留。按键备用选择会存档；串口 `calibrate` 会恢复倾斜控制配置。

请准备 FAT 格式 microSD。`/echo-a.dat` 和 `/echo-b.dat` 轮换写入带版本、代数、CRC32 的快照，关闭并回读验证后才确认成功。保存已解锁/完成位图、各关最高星数、备用输入配置、设备令牌、单调事件序号、随机存档 epoch 和最多 64 条未确认成绩。写入发生在通关、配置变化、配对、云端确认和新一轮开始，不在移动时写入。

队列满时不覆盖旧事件。写失败明确显示未保存；先回主页同步或检查 SD，再重试保存。双快照可恢复一个损坏文件；FAT 介质、电源完整性及两个文件同时损坏仍须真机断电验证。令牌保存在可拆卸 SD，请按设备凭据保护此卡，遗失后在网页撤销并重新配对。

地图常量放在 Flash；游戏不使用全屏帧缓冲。桌宠复用 192×111×2 = 42,624 B 的局部脸部缓冲。游戏按旧/新角色格和机关变化重绘，结果页局部动画。网络只在主页或用户明确发出主页串口命令时运行，驱动连接可能短暂阻塞主页，所有游戏屏幕禁止网络工作。

构建时的静态 SRAM/Flash 数值见 TEST_REPORT。静态占用不含脸部堆缓冲、RPC 任务栈、TLS 与 FS 动态分配；需要实体测量最低空闲堆和栈高水位，不能仅根据链接器结果保证真机峰值内存。

依据：[Seeed SD 读写](https://wiki.seeedstudio.com/Wio-Terminal-FS-ReadWrite/)、[Seeed Wi-Fi/TLS](https://wiki.seeedstudio.com/Wio-Terminal-Wi-Fi/)、[网络固件前置条件](https://wiki.seeedstudio.com/Wio-Terminal-Network-Overview/)、[Microchip SAM D5x/E5x 手册](https://ww1.microchip.com/downloads/aemDocuments/documents/MCU32/ProductDocuments/DataSheets/SAM-D5x-E5x-Family-Data-Sheet-DS60001507.pdf)。新存档 epoch 使用 SAMD51 TRNG，读取超时不声称存档成功。
