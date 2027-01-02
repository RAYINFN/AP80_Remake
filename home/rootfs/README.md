# AP80 独立根文件系统 4.2.3 测试版

仅用于初代 Hidizs AP80。构建从空目录开始，不解包旧 SYSTEM.UBI，不依赖任何实验固件、fw/system.zst 或旧 Buildroot 骨架。官方 2.3 包仅提供 UBOOT.BIN、UIMAGE.BIN、VERSION.TXT 和原包占位文件。升级描述使用 full_upgrade=yes，只列出原内核与新根文件系统。没有恢复分区。系统和升级包的自定义版本均为 4.2.3，/etc/ap80_profile 为 phase12。

**未经实体机验证。** 原厂升级流程可能格式化内部存储。试机前请单独备份内部文件、播放列表和设置，确认有可用的恢复手段。不要仅依赖自动备份。上一版见 [4.2.0](../../firmware/releases/V4.2.0/)，[旧版记录](history.md)保留了先前的测试条件。

## 组成和边界

- busybox.sh 校验并交叉编译 BusyBox 1.37.0。随仓库保存[上游源码](https://busybox.net/downloads/busybox-1.37.0.tar.bz2)、GPLv2 许可证以及基于 Buildroot 2025.02.6 的配置。/sbin/init、/bin/sh、mdev、挂载及 UBI 卷操作等由静态 musl 程序提供。命令链接由目标程序的 --list-full 生成。
- system/ 提供新启动流程、账号、设备规则和项目脚本。保留 AP80 的蓝牙启动、性能模式、LCD 调校、SD 卡和备份恢复逻辑。保留原来的串口按回车进入 shell 和可选 USB 调试。没有继承 SSH 授权、shell 历史、随机种子、缓存和旧系统账号。root 密码登录锁定，控制台仍具备本机 root 权限。
- rcS 先挂载虚拟文件系统并初始化设备，仅在已连接的空 UBI1 上新建 data_vol。若 /data 无法挂载为可写 UBIFS，停止启动播放器和蓝牙服务，不自动格式化。仍支持由 /data/recovery_all 明确触发的原厂重置。rcK 关闭性能模式和蓝牙，保存随机种子并同步存储。
- 重新编译 ap80、ap80-watch、apd、apbt，均使用静态 musl。lcdctl、ap80oc 和 wallconv 从项目源码编译。动态加载器及 glibc 来自 MIPS 交叉工具链，本次为 Debian glibc 2.40，声明的最低 Linux ABI 为 3.2。官方内核镜像标记为 3.10.14。内核文件未变，旧项目已有的 LCD 启动调校仍会在运行时生效。
- [vendor.sha256](vendor.sha256) 限定从官方 2.3 单独保留的 26 项兼容文件，涵盖 CSR8811 配置、蓝牙工具、存储与闪存工具、FUSE、NTFS、zlib、USB 脚本、重置脚本和两种字体。每次构建均核验哈希。新增文件不会自动进入镜像。未实现所有厂商二进制的源码替代。
- system/usr/resource 保留前版已处理的 PingFang 字体和蓝牙名称。构建还使用项目中的拼音数据、中文排序表、JPEG 静态库和预先编译的音频依赖。发布前请确认字体、第三方库和厂商组件的再分发许可。

## 构建与验证

Linux x86-64 主机需要 Bash、GNU Make、原生 GCC、MIPS 小端交叉工具链及 glibc 开发文件、项目的 mmcc、Linux UAPI 头文件、Python 3.10 以上和 ubi-reader 0.8.16、7z、fakeroot、mtd-utils、genisoimage、qemu-user、qemu-system-mips、dosfstools。按 home/bt5/deps.sh 准备 FFmpeg 和 FDK AAC 依赖。路径避免空格。以下命令从仓库根目录执行，输出目录均须不存在。

```bash
export MIPS_UAPI=/usr/mipsel-linux-gnu/include
export AP80_BT_DEPS="$PWD/home/bt5"
bash home/rootfs/build.sh /tmp/ap80-build
python3 home/rootfs/test-tools.py /tmp/ap80-build
python3 home/rootfs/boot-test.py /tmp/ap80-build/system.ubifs /tmp/ap80-vm
bash home/rootfs/test-failed-mount.sh /tmp/ap80-build /tmp/ap80-fault
(cd /tmp/ap80-build && sha256sum -c SHA256SUMS)
```

AP80_BT_DEPS 指向包含 ff、fdk、src 的目录。使用独立安装的交叉工具链时，AP80_SYSROOT 指向其含 usr/mipsel-linux-gnu 的根目录。SEVENZIP 和 FAKEROOT 可指定主机程序。JOBS 控制 BusyBox 并发编译数。镜像 UUID 和打包时间会影响最终哈希。

pack.sh 用 fakeroot 记录 0:0 属主，生成 UBIFS 后重新提取整个 UPT，检查内核、U-Boot、分区校验值、文件内容、权限、属主及链接。test-failed-mount.sh 在独立副本中将 /data 挂载点替换为普通文件，只生成模拟器故障镜像，禁止用于升级。

## 4.2.3 ALAC 播放

沿用 `bt5/ff.sh` 启用的 FFmpeg ALAC 解码器。曲库按音频流识别 ALAC 和 AAC，歌曲信息同时显示编码和容器。升级后的首次扫描会重新读取旧索引中可能包含 ALAC 的文件。文件管理器与曲库共用音乐扩展名判断。`.alac` 文件仍须包含可识别的容器及解码配置。

单声道和双声道在采样率无需转换时，按帧将平面整数样本直接写入播放器的双声道 24 位 PCM 缓冲区。单声道复制到左右声道。原有重采样和多声道混音路径不变。

在 home 下使用安装了 FFmpeg、mmcc 和 qemu-mipsel 的环境运行下列测试。第二条命令需要独立的临时目录环境，且没有运行中的 apd 服务。

```sh
python3 bt5/t/alac.py "$BUILD"
python3 bt5/t/playback.py --alac qemu-mipsel "$BUILD/root/usr/bin/apd"
```

## 4.2.3 休眠和播放器导航

移除 4.2.1 引入的 120 秒 RTC 周期唤醒，继续使用原厂内核的 mem 休眠。关闭闲置自动关机后，休眠不操作 RTC。开启时只为自动关机设置一次闹钟。接电后再熄屏仍会阻止深度挂起。若休眠期间才插电且硬件没有唤醒系统，需手动唤醒一次才能重新检测供电。

首次开机引导依次显示欢迎页、语言选择和底栏操作说明。语言选项与设置页共用，返回键可重新选择。点击“进入音乐库”保存完成标记。升级时保留已有标记，已完成引导的设备直接进入播放器。

播放器各页去掉独立标题栏，列表从状态栏下方开始。搜索框、收音机操作和多选控件保留各自的触摸区域。

音乐库是播放器的主页面。底栏依次为返回、全屏播放、音乐库和设置。返回逐级退出，音乐库直接回首页。移除原桌面、任务卡片、电子书、状态栏下拉和系统边缘手势。

首页使用两列四行布局，点击搜索框即可在原页面筛选歌曲。播放条仅保留曲名和进度。收音机要求检测到有线耳机。熄屏后唤醒直接回到原页面，不再生成壁纸或显示锁屏页。

全屏播放页的歌词键可切换歌词和封面，播放模式键在下一曲右侧。点击歌名可打开歌曲菜单并进入播放队列，点击队列中的曲目或再次点击歌名可收起队列。长按电源键显示关机和重启菜单，10 秒未选择会自动关闭。

每次 SD 卡挂载成功后立即请求扫描。扫描完成时如果手指还按在屏幕上，等触摸结束再切换曲库索引。触摸事件丢失时取消不完整的手势，避免误操作。退出 UMS 时重新检查本地挂载状态，短时间内进入和退出 UMS 也会触发扫描。扫描不再比较剩余空间，已有曲目仍可复用未变化文件的标签。存储页只查询文件系统容量，不遍历目录。

在 home 下运行 `bash ui/t/home.sh "$BUILD"` 检查页面栈、UMS 退出后的重新扫描和耳机状态对收音机的影响，BUILD 为构建目录。安装 Pillow 后运行 `python3 rootfs/boot-test.py "$BUILD/system.ubifs" /tmp/ap80-ui-test --player-ui` 可在新的虚拟机目录内验证导航与播放并保存截图。下方 4.2.1 小节的休眠测试命令会运行新版用例，覆盖关闭自动关机时零 RTC 调用、单次自动关机、按键唤醒与充电保护。

## 4.2.2 单核调度测试

保留 4.2.1 的熄屏充电策略。官方内核、1008 MHz 默认频率和可选 1200 MHz 性能模式不变。没有新增线程。以下优先级由用户态请求，是否生效取决于内核支持与进程权限。

- 本地和蓝牙 PCM 输出线程申请 SCHED_RR 20，失败时尝试 nice −12。
- 曲目解码线程在缓冲低于 200 ms 时申请 nice −5，达到 500 ms 后恢复 −2。首次尚无有效采样率时使用 32768 帧门槛。96 kHz 及以上播放且缓冲曾填满时，按 16384 帧空位唤醒解码线程，其余仍按 8192 帧。暂停、跳转和换曲保留原唤醒逻辑。
- 播放音乐、收音机、USB DAC 或蓝牙流期间，页面动画不再额外提高 6 级优先级。转场中途开始播放也会尝试恢复原优先级。

在 home 下运行调度测试。BUILD 指向 system.sh 的构建目录。

```sh
mmcc -static -O2 bt5/t/priority.c -pthread -o /tmp/ap80-priority
qemu-mipsel /tmp/ap80-priority
python3 bt5/t/playback.py qemu-mipsel "$BUILD/back/usr/bin/apd"
```

96 kHz 模拟声卡播放 5 秒，QEMU 进程所有线程的自愿切换总数，4.2.1 三次为 709、705、709，4.2.2 为 472、470、471。另测 96 → 44.1 → 192 → 96 kHz 切歌及蓝牙 PCM。模拟结果不能推算真机 CPU 使用率、功耗或丢帧。实机对比应固定频率、曲目和蓝牙编码，检查播放连续性、界面帧耗时及各线程实际调度策略。

## 4.2.1 熄屏充电测试

仅凭 USB 数据连接无法判断墙充是否存在。现在通过 AXP 的 ACIN 和 VBUS 输入位判断外接电源。插电时允许关闭显示，阻止深度挂起和闲置自动关机。满电时即使充电电流为零也保留保护。电源状态读取失败时暂缓挂起。拔线后重新计算空闲时间。没有改动充电电流、电压、温度保护或内核。

4.2.1 和 4.2.2 深度休眠时用 RTC 每 120 秒复查供电，原有自动关机到期更早时优先按到期时间唤醒。仅定时复查时保持黑屏。RTC 设置失败时退回熄屏待机，120 秒后允许重试。周期性唤醒和退回浅待机均可能增加耗电。RTC 写入成功不能证明板上唤醒线路正常。

在 home 下运行以下模拟测试。测试替代了电源芯片和 RTC，不能验证充电电流。

```sh
mmcc -static -O2 -Wall -Wextra ui/t/standby.c -o /tmp/ap80-standby
qemu-mipsel /tmp/ap80-standby
```

实机请在电池未充满、设备温度正常时使用同一墙充和线缆，停止播放并开启休眠。先接电再熄屏，观察 3 分钟。然后拔线并等待熄屏 30 秒，再接电并等 3 分钟。两轮均可用 USB 功率计观察输入，并在唤醒后核对电池页的充电状态、电流和电量变化。最后拔线测试按键唤醒和自动关机。

## 4.2.0 后台播放标记

后台按钮固定显示“全部清除”。播放器正在播放时，应用名右侧显示小三角，清理后保留播放器及播放服务。暂停并同步状态后图标消失，卡片可移除。测试命令见 Phase 7，已增加标题宽度、图标位置和蓝牙接收状态检查。

## Phase 8 动画和屏幕绘制

- 缩放转场根据最终整数坐标、尺寸、圆角、亮度和混合比例复用相同画面。后台卡片也比较混合模式。只有成功取得缓冲区才记录状态。无位移的全屏淡化可以连续混合整幅图。
- 转场直接写入屏幕后，每个缓冲区只需清除 135 字节的图块有效标记。原来每次清除 86,400 字节的校验表。下次绘制失效图块时强制写入全部像素并重建校验值。
- 不透明壁纸和渐变完整覆盖图块时跳过清零。组外被完全遮挡的底层命令可跳过。半透明、圆角边缘及裁剪区域保留底图。
- 延续上一版播放保护，无新增线程。解包比对仅 UI、版本号和阶段标记变化。[校验值](../../firmware/experimental/rootfs-phase8/SHA256SUMS)

在 home 下运行测试，将 BUILD 指向 system.sh 的构建目录。两项测试可追加 dump 参数将原始帧输出到标准输出。

```sh
flags="-static -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections"
mmcc $flags ui/t/tiles.c "$BUILD/ui/on/render.o" -lm -o /tmp/ap80-tiles
mmcc $flags ui/t/transitions.c "$BUILD/ui/on/ui.o" "$BUILD/ui/on/render.o" -lm -o /tmp/ap80-transitions
qemu-mipsel /tmp/ap80-tiles
qemu-mipsel /tmp/ap80-transitions
```

MIPS QEMU 对比 Phase 7 和 Phase 8 的 48 帧图块场景和 243 帧转场，输出逐字节一致。缩放测试的前 40 步均匀取样，后 41 步密集覆盖末尾 1% 的进度。该序列的绘制次数从 81 降至 46，不能换算为真机帧率提升。实机复测按下文 Phase 6 的方法固定频率与播放方式，分别记录连续桌面滑动、反复开关应用、切换后台卡片的结果。

## Phase 7 播放保护

播放器正在播放时，上滑卡片会回弹，“清除其他”保留播放器，内存紧张时优先回收其他应用。清理操作不再向独立运行的 apd 发送暂停命令。暂停或停止且状态同步后可清除卡片。沿用 Phase 6 显示调度。[固件校验值](../../firmware/experimental/rootfs-phase7/SHA256SUMS)

4.2.3 已移除任务管理器。此前的卡片清理测试仅适用于旧版本。

上一轮真机记录的 20 个窗口平均 TE 为 60.11 Hz，LCD 为 34.38 FPS。51 个完整 UI 窗口中有 340/2034 次耗时超过 16.644 ms，绘制平均 7.564 ms，排队平均 0.847 ms，取缓冲与提交错误合计为零。所有窗口末次采样均为 bt=0，无法据此评估蓝牙播放开销。需在相同滑动场景下复测。

## Phase 6 显示调度和测量

真机基线为 20 个约三秒的窗口，面板同步脉冲均值 60.105 Hz，LCD 中断估算均值 43.99 FPS，范围 21.5 至 54.1 FPS。单独的探测记录显示典型传输约 8.66 ms。静止画面和去重会降低提交次数，以上数据不能直接换算成掉帧数。

- 用户态只在已有队列等待期间观察已排队到发送中的状态变化，以两次读数中点估算发送时刻。初始周期 16,644 微秒，按后续观测平滑更新。每帧校正最多 1 毫秒，超过八周期无新参考或状态异常时恢复软件时钟。没有直接读取每个 TE 中断，不能保证硬件锁相。
- 队列等待根据预测时机在 400 与 1,200 微秒之间选择，累计请求睡眠仍不超过 32 毫秒。双缓冲继续由驱动分配。转场结束只提交一次完整画面，另一缓冲区按已有分块记录重绘。等权混合改用整数运算。蓝牙播放期间更早启用已有的轻量动画模式，临时触发不会永久改变后续转场。
- 计时默认关闭。SD 卡根目录只放空文件 `fps_test.txt`，移除 `te_test.txt`，重启约 20 秒后连续滑动 60 秒。分别测无播放、本地播放、蓝牙播放，保持相同操作与 CPU 频率。每轮另存 `fps_result.txt`，测试完成后移除触发文件。运行 `python3 home/rootfs/frame-report.py fps_result.txt` 读取报告。
- UI 记录每秒最多写一次到 tmpfs，测试结束后脚本合并到 SD 卡报告。prep_us、grab_us、draw_us、queue_us、send_us 分别是准备、取缓冲、取到缓冲后绘制、等待前一帧出队、提交调用的平均微秒数。send_us 不代表 DMA 完成耗时。peak_us 是窗口内最高总耗时，over 统计超过 16,644 微秒的次数。bt 为窗口末次采样的蓝牙播放标记，quick 为缓存路径次数，waits 为等待次数，edges 为观测到的发送边沿数，errors 为取缓冲或提交错误数。

MIPS QEMU 通过虚拟队列和时钟回绕、单次末帧提交、65,536 对灰阶中点混合、3,840 组缩放、双缓冲像素、模拟播放和整机启动恢复测试。模拟 8.144 毫秒队列等待时，唤醒 11 次，固定 400 微秒轮询需 21 次。未实测新版真机帧率。UPT 与 Phase 5 同为 24,174,592 字节。[校验值](../../firmware/experimental/rootfs-phase6/SHA256SUMS)

在仓库根目录运行新增测试。

```bash
for test in panel finish; do
    mmcc -static -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
        "home/ui/t/$test.c" -lm -o "/tmp/ap80-$test" && qemu-mipsel "/tmp/ap80-$test" || exit 1
done
```

## Phase 5 验证记录

最终 UPT 为 24,174,592 字节，内部 UBIFS 为 20,951,040 字节。SHA256 见[固件校验文件](../../firmware/experimental/rootfs-phase5/SHA256SUMS)。二次提取与输入文件树一致。已检查 35 个 ELF、20 个动态程序和 283 个 BusyBox 命令入口。官方内核和 U-Boot 与 2.3 逐字节相同。

在 QEMU Malta、XBurstR2、64000K 内存、新建模拟 NAND 和 FAT 卡下，最终包从启动虚拟机到检测到 UI、apd 和帧缓冲耗时 10.86 秒。一次测量的 MemAvailable 为 10,148 KiB。确认 PID 1 为新 BusyBox，/data 初次创建及读写、SD 挂载、壁纸、触摸、异常重启与正常退出均通过。故障镜像在 /data 挂载失败时没有启动 ap80、apd、apbt 或守护程序。另通过选择性备份与恢复、封面转换、模拟播放、暂停恢复和蓝牙 PCM 测试。

模拟器使用仓库的 Malta 测试内核和模拟显示，未验证官方内核引导新系统、实体 NAND、真实升级与恢复、蓝牙射频、DAC、屏幕、超频、休眠、USB 或 exFAT/NTFS 卡。首次上机建议保持默认频率，先验证冷启动与存储完整性。
