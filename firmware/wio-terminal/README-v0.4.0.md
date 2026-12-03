# ECHO v0.4.0 / GRAVITY SHIFT

本版本扩展 v0.3 Wio Terminal 工程，加入第二款完全本地运行的游戏。原 LIGHTBOUND 与桌宠仍可用。

```sh
cd firmware/wio-terminal
pio run
pio run -t upload --upload-port <设备端口>
pio device monitor -b 115200
```

Windows 端口示例 COM7；Linux 示例 /dev/ttyACM0。双击 Wio 电源/复位开关进入引导模式（以实体设备行为为准），选择引导端口。固件应用地址 0x4000，不把 firmware.bin 写到芯片地址 0 覆盖 bootloader。PlatformIO 的 sam-ba 上传器处理正确位置。

隔离 Docker 构建（不是在设备上运行 Docker）：

```sh
docker build --platform linux/amd64 --output type=local,dest=../../outputs/wio-v0.4.0 .
```

固定 PlatformIO 6.1.19、atmelsam 8.3.0、Seeed core 1.8.5 与驱动提交。输出 firmware.bin 和 firmware.elf，不提交产物。网络慢时可通过 Docker 常规 HTTP_PROXY/HTTPS_PROXY 构建参数配置本机代理；不要把代理或凭据写进镜像源码。

反复开发可先缓存工具链，之后使用相同版本镜像避免重复下载：

```sh
docker build --target toolchain -t echo-wio-toolchain .
docker build --build-arg TOOLCHAIN_BASE=echo-wio-toolchain --output type=local,dest=../../outputs/wio-v0.4.0 .
```

默认 `TOOLCHAIN_BASE=toolchain` 仍从 Dockerfile 固定基础镜像完整建立环境，不依赖预先存在的本地镜像。两种方式都重新复制当前 PlatformIO 配置、生成地图、运行主机验证并编译当前源码。

开机显示 ECHO。中心 → Games → GRAVITY SHIFT → 关卡 → 中心开始。首次倾斜使用 Games → Calibrate sensors；方向需按真实拿持姿态标定。无传感器时游戏显示 SENSOR UNAVAILABLE，A 明确启用五向备用控制。B 暂停；暂停中 B 返回关卡；C 长按一秒重开。

要跨重启保存，请插 FAT 格式 microSD；没有卡或写失败会提示未保存，未确认事件不被覆盖。关卡结果页中心可重试保存。先确保 SD 正常，再进行正式五关体验。

串口命令：`help`、`status`、`test lcd`、`test accel`、`test light`、`calibrate`、`pair CODE`、`sync`。诊断不替代屏幕交互。网络命令仅在桌宠主页接受；`status` 可在游戏内查询真实输入与队列。

文档：

- [游戏设计](docs/GRAVITY_SHIFT_GDD.md)
- [规则与状态](docs/GAME_MECHANICS.md)
- [五关地图、参考最优解](docs/LEVEL_DESIGN.md)
- [硬件、内存、存档](docs/HARDWARE.md)
- [配对、TLS、同步协议](docs/CLOUD_API.md)
- [数据库迁移](docs/SCHEMA_CHANGES.md)
- [验证与待真机确认事项](docs/TEST_REPORT.md)

网页仍使用仓库根目录既有 Compose 启动。新游戏不提供网页可玩版本；登录后 Games 页查看收藏、成绩、设备与配对。不要用本地验收步骤操作现有公网服务。
