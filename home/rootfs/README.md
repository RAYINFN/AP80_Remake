# AP80 精简 RootFS 实验版

适用于初代 AP80。输入为本仓库的官方 2.3 包和 `4b8edc2` 的音频调度测试包。构建过程不修改这两个包，不包含恢复分区。包内仍显示 4.1.2，可通过 `/etc/ap80_profile` 确认测试版，当前构建为 `phase3`，前一版 `phase2` 对应提交 `4ce0f6c`。 `phase1b` 对应提交 `6a6116b`。旧版 `phase1` 对应提交 `cca2e66`。

## 构建边界

使用 Buildroot 2025.02.6 的 `skeleton-custom` 目标组装目录，重新交叉编译 musl 静态 UI、守护程序和蓝牙服务 apbt，再生成 UBIFS 和 UPT。保留已有 BusyBox init、glibc 2.16、apd、字体、升级工具、蓝牙及文件系统辅助程序。配置中的 `BR2_INIT_NONE` 表示不再额外安装 init。当前阶段仍依赖基线固件中的二进制文件。不要把 defconfig 直接用于完整的 Buildroot world 构建。

- 删除无调用方的 GNU coreutils 和 timeout 包装脚本，删除缺少 ext2fs 等依赖的 mke2fs 及其别名、mkfs.jffs2、liblzo2 和 libncurses。依赖这些工具的自定义脚本须单独检查。保留 FAT、exFAT、NTFS、UBI 和 NAND 工具。
- SD 卡仅由播放器启动脚本同步挂载，挂载完成后仍按原顺序恢复备份。保留热插拔路径。存在 fps_test.txt 才启动帧率测试。串口改为按回车启动 shell，BusyBox 仍保留一个等待进程。USB 调试和播放器崩溃恢复保持原样。
- 脏页后台回写和阻塞阈值分别为 1 MiB、3 MiB，回写检查间隔 2 秒、过期时间 5 秒。修正 swappiness 拼写，设为 10，无交换设备时不影响正常换页。保留 2 MiB 最低空闲内存和 UI 现有的动态内存策略。
- 模拟器的 mtd3 为 rootfs。恢复探测跳过名称为 rootfs 的分区，其他情况沿用原来的检测。仅在内核提供相应节点时写入 hotplug 和君正复位设置。

## 复现

在 Linux x86-64 上准备干净的 [Buildroot 2025.02.6](https://github.com/buildroot/buildroot/tree/2025.02.6) 源码、Buildroot 主机依赖、项目的 mmcc 和 mipsel-linux-gnu-strip、readelf、7z、fakeroot、mtd-utils、genisoimage、ubi-reader 0.8.16、qemu-user、qemu-system-mips 和 dosfstools。提取工具用该版 ubi-reader 的内部接口核对属主，并在普通用户目录恢复权限。仅用于仓库内已校验的可信镜像。构建路径请避免空格。

编译 apbt 需要按 home/bt5/deps.sh 准备 MIPS 静态音频库。默认从 home/bt5 读取 ff、fdk 和 src，也可以设置 AP80_BT_DEPS 指向已有这三个目录的依赖树。如果 mmcc 缺少 Linux UAPI 头文件，设置 MIPS_UAPI 指向交叉工具链的目标 include 目录。构建脚本在新工作目录中编译 apbt 和 LDAC，跳过依赖树中旧的目标文件。

在仓库根目录执行以下命令。输出目录和两个测试目录必须尚不存在。可通过环境变量 SEVENZIP 和 FAKEROOT 指定可执行文件路径。

```bash
bash home/rootfs/build.sh /path/to/buildroot-2025.02.6 /tmp/ap80-build
python3 home/rootfs/boot-test.py /tmp/ap80-build/iso/SYSTEM.UBI /tmp/ap80-baseline
python3 home/rootfs/boot-test.py /tmp/ap80-build/system.ubifs /tmp/ap80-phase3
```

脚本会核对输入包、内核及 U-Boot，检查 ELF 依赖和脚本解释器，回读 UPT 并比对 UBIFS、文件内容、模式和链接，使用固件自身的加载器检查动态程序。通过后生成 `update.upt` 和 `SHA256SUMS`。UBIFS UUID 和镜像时间戳会影响不同构建的哈希。

启动测试使用仓库预编译的 Malta 内核、64000K 内存、全新模拟 NAND 和空白 FAT 卡，核对挂载、进程稳定性、帧缓冲变化和数据读写。旧 VM 的 `INIT no player` 检查指向已替换的 hiby_player，测试改为直接检查 ap80 和 apd。测试结束后只终止本次启动的 QEMU。

**未经实体机验证。** 真机试验前备份内部存储，确认可用的恢复方式。重点检查冷启动、SD 热插拔、关机写回、蓝牙接收和发送、切歌并发扫描、待机唤醒。保留音频调度版作为回退包。

## 第一版 phase1 验证记录

同一云机器、QEMU 10.0.13、XBurstR2、64000K，每次使用新建的空白模拟存储。计时从启动 QEMU 到检测到 ap80、apd 和非空帧缓冲，六秒后读取 MemAvailable。测试版的第二次构建与第一次回读的文件树内容一致，第四次数据来自最终包。

| 指标 | 基线 | 精简版 |
| --- | --- | --- |
| UBIFS 字节数 | 21,839,872 | 20,824,064 |
| UPT 字节数 | 25,063,424 | 24,047,616 |
| 启动秒数 | 14.60、14.28、13.50 | 12.63、11.29、11.00、16.29 |
| MemAvailable（KiB） | 9596、10948、9876 | 9912、9580、10360、9664 |

启动中位数从 14.28 秒降至 11.96 秒，但区间重叠，宿主机负载会影响结果。未见稳定的内存收益。最终包通过 55 个 ELF 的静态依赖检查、36 个动态程序的加载器检查、两次 UBIFS 挂载检查（根目录和数据分区）、模拟 FAT 卡挂载、数据写入、触摸后的帧缓冲变化和进程稳定性检查。未在实体机测量音频中断、续航或闪存寿命。

## phase1b 空闲调度与守护进程

- 保留挂卡、屏幕调校、恢复备份和壁纸初始化顺序。启动脚本用 exec 把自身替换为静态链接的 ap80-watch。它阻塞等待 UI 退出，常驻进程数量不变。异常退出才调用 shell 写入 /data/last_exit.log，清理 apd 和 wallconv 后重启。连续超过三次运行不足 60 秒时等待 10 秒，其余等待 1 秒。正常退出时停止守护。
- 亮屏且 apd 已就绪、未加载曲目、无待处理播放命令、蓝牙关闭、USB DAC 和收音机均未启用时，主循环轮询上限从 100 ms 延长至 200 ms。触摸和按键仍由 poll 唤醒，动画和按键定时器可提前结束等待。空闲时耳机、SD 卡和 USB 状态变化可能稍晚被检测到。保留灭屏和播放期间的原有等待上限。
- UPT 从 24,047,616 增至 24,174,592 字节，增加一个 124 KiB 的 UBIFS 逻辑擦除块。保留原版 glibc 和动态程序，音频服务、蓝牙编解码器、内核及 U-Boot 均未改动。

对照测试使用同一份 boot-test.py，分别传入两个实验包中提取的 SYSTEM.UBI 和不同的新工作目录。触摸离开欢迎动画后，读取两次 /proc，间隔为客户机内 sleep 10，按实际 uptime 差值计算主线程自愿上下文切换率。该指标不能直接换算为整机唤醒次数、CPU 占用或续航。PSS 包含按比例分摊的共享页，不能把进程 PSS 的降幅视为系统净释放内存。

| 两次独立启动的测量值 | phase1 | phase1b |
| --- | --- | --- |
| UI 主线程自愿切换（次/秒） | 9.74、9.67 | 4.88、4.90 |
| 守护进程采样末尾 PSS（KiB） | 330、328 | 40、40 |
| 守护进程私有脏页（KiB） | 72、76 | 12、12 |

两次 phase1b 均通过模拟器故障恢复和正常退出检查。测试向模拟器内的 UI 发送 SIGKILL，确认退出码 137 写入日志，守护进程 PID 不变，UI 和 apd 获得新 PID。再向新 UI 发送 SIGTERM，确认守护程序随 UI 退出。未实测真机低内存、连续崩溃退避或播放期间的表现。

## phase2 蓝牙接收优化

与 phase1b 回读文件树相比，只有 /usr/bin/apbt 和 /etc/ap80_profile 变化。UPT 共 24,047,616 字节。包中的 UIMAGE.BIN 和 UBOOT.BIN 与官方 2.3 逐字节一致。

- 蓝牙接收期间，仅收到媒体包且仍处于播放状态时，设备列表最多间隔一秒刷新。管理事件、控制命令、连接变化和手动断开标记到期仍触发更新。状态文件发布失败后允许重试。
- 手机不提供 BIP 封面服务或重试耗尽后，封面线程退出，同一会话不再创建。下一次 AVRCP 会话允许重新探测。支持封面传输的连接仍保留工作线程。
- 在 MIPS QEMU 下模拟 10 秒内 2,000 批纯媒体事件，设备列表快照从每批一次降至总计 10 次。模拟 SDP 返回空服务记录后，工作线程完成一次查询并退出。测试命令见 [固件说明](../../firmware/README.md)。
- 通过 5 种编解码器回环、8 种滤波器控制、16 组重采样对比、手动断开与重连、模拟 PCM 播放和线程清理测试。整机模拟通过挂载、触摸、UI 异常重启和正常退出测试。未测量实体 AP80 上的蓝牙 CPU 占用、射频丢包、DAC 输出或续航。

## phase3 蓝牙 PCM 和页面动画

与 phase2 回读文件树对比，只有 ap80、apbt 和版本标记变化。UPT 共 24,174,592 字节，增加 124 KiB。内核与 U-Boot 均和官方 2.3 逐字节一致。测试包不含恢复分区。

- 蓝牙接收进入稳定播放后，若变速比为 1、相位为零、滤波历史完整且数据块连续，直接从环形缓冲区生成输出。每 1,024 个立体声采样帧可省去一次 8 KiB 中间复制。首次启动、跨环、时钟修正等情况保留原路径。直接输出时在锁内更新最多 31 帧滤波历史，设备写入和变速滤波仍在锁外。
- 推入与上滑动画按实际像素位置、视差和暗度判断重复帧。保留原有弹簧时间步进、触摸处理、淡入和缩放逻辑。检测到蓝牙正在收发音频时，新开始的转场不再临时提高 UI 优先级。播放状态在转场开始时采样，已有转场保持原优先级直到结束。
- MIPS QEMU 测试在 44.1、48、88.2、96 kHz 下逐样本对比直接输出、跨环和时钟修正，均通过。另通过 16 组重采样、8 种 DAC 滤波控制、5 种编解码器回环、手动断开重连和模拟播放测试。
- 动画测试检查 65,537 个进度值的绘制参数。以固定 16 ms 步长运行四段弹簧动画，推入和返回各从 27 次绘制降至 26 次，上滑和返回各从 30 次降至 28 次。双缓冲结果逐步与强制重绘逐像素一致。此结果只描述该测试轨迹，真机帧率、蓝牙 CPU 占用和抢占延迟尚未测量。
- 整机模拟通过启动、挂载、触摸、异常重启与正常退出检查。实机应重点检查蓝牙双向播放时反复切换页面、音频断续、封面更新、拖动跟手性及退回动画。

构建完成后在仓库根目录运行以下测试。蓝牙测试命令见[固件说明](../../firmware/README.md)。

```bash
set -e
mmcc -static -O2 home/ui/t/motion.c -o /tmp/ap80-motion
qemu-mipsel /tmp/ap80-motion
mmcc -static -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
    home/ui/t/frames.c /tmp/ap80-build/ui/on/{ui,render}.o -lm -o /tmp/ap80-frames
qemu-mipsel /tmp/ap80-frames
```
