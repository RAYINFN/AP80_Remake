# AP80 内核调度实验

此目录独立于 4.2.2 的固件打包流程。**不要把 Phoenix 或 Malta 内核写入 AP80。** 实机所需的 AP80 板级源码、原始配置及设备驱动尚未配齐。

## 基线

从初代 AP80 官方 2.3 包提取的 UIMAGE.BIN 是 gzip 格式 MIPS uImage。加载地址为 0x80010000，入口为 0x803D6BC0。镜像 SHA256 为 `8de542123f72d6d839427936f7a20882abf790f553ba27b245174d96da56ec93`。内核版本字符串为 Linux 3.10.14 PREEMPT，编译器为 Ingenic 2015.02 GCC 4.7.2。镜像可见 ingenic-ap80、ap80-es9218-i2s 及 CW2015 标识。

实验使用[君正 X1000 Linux 3.10.14 参考树](https://github.com/hx1056211238/ingenic-linux-kernel3.10.14-x1000-v6.0-20170428/tree/4f1a99e1a644dbc2b8d5cfa47e844decc5b690f0)。该树的 X1000 板级目录有 Phoenix、Halley2 和 Pansy，缺少 AP80 板级目录和 ES9218 驱动。home/k 下的 Linux 6.8.12 是另一套模拟环境。移植至实机前还需核对 LCD/TE、触控、按键、供电、音频、蓝牙、闪存分区和唤醒线路，先验证无调度改动的板级基线与恢复流程。

## CFS 补丁

`ap80-cfs.patch` 用于单核 MIPS。CONFIG_AP80_CFS_WAKEUP 默认不编译。启用该选项后，内核仍以原策略启动。仅新内核提供 `/proc/sys/kernel/ap80_wakeup`，写 1 启用，写 0 恢复。

当 nice ≤ −2 的普通用户任务唤醒，当前运行的是 nice ≥ +5 的用户任务，且二者直接位于同一 CFS 组时，将此次抢占判断的基础唤醒粒度减半，再执行原有的权重换算。参考树默认基础值 1 ms，实验值 0.5 ms。该数值不是实际延迟保证。判定使用 nice，其他满足条件的应用也会受影响。跨组比较、fork、候选任务选择、实时调度和系统频率保持不变。此改动可能增加抢占次数，目标是减少后台扫描对音频补充和前台交互的干扰。

## 复现

在 home 下执行，需 GNU make、GCC 14 mipsel-linux-gnu 交叉工具链、mmcc、Python 3、主机 C 编译器、patch、bc、curl、QEMU MIPS 和常用 GNU 工具。使用新的绝对路径，已有源码压缩包可用 ARCHIVE 指定绝对路径。

```sh
bash kernel/build.sh /tmp/ap80-kernel-run
bash kernel/boot.sh /tmp/ap80-kernel-run/malta
```

1. 固定源码提交并校验归档 SHA256。测试脚本提取实际决策函数，隔离权重换算，在编译开启和关闭两种情况下分别验证 1,600 组 nice 组合及边界。
2. 用 phoenix_linux_sfcnand_ubi_defconfig 编译 X1000 的整个调度子系统 kernel/sched/built-in.o 和 sysctl.o 并核对符号。为旧内核使用 GCC 5 兼容头配合 GCC 14，不能据此断言与厂商工具链完全等价。
3. 在单独的 Malta 源码副本上禁用 MXU、改用通用板名、调整早期串口顺序。构建单核 64 MiB 模拟器内核和最小 initramfs。测试程序检查默认关闭、开启、非法值拒绝及恢复，并在两种状态下运行管道读写。测试完成后 PID 1 保持空闲，外部超时结束模拟器。

## 工具链和模拟边界

- 此处的 MIPS 汇编器默认启用 Loongson 3 的 LL/SC 修正，会在旧内核的 futex 异常表所指位置插入一条 sync 指令。X1000 和 Malta 24Kf 构建显式使用 `-Wa,-mno-fix-loongson3-llsc`。没有删除内核 futex 自检。
- 3.10 的 MIPS bootmem 以 initrd 末尾和内核末尾中的较高者作为起始保留区终点。用 QEMU loader 把测试 initramfs 放在物理地址 8 MiB，避免 64 MiB 模拟机的页描述符分配失败。地址仅用于本目录的最小 Malta 测试内核。
- 老源码配合 GCC 14 会产生属性、旧代码布尔运算和链接段权限等警告。这里只验证调度路径的构建和基本功能，不能以模拟器时延推断实机丢帧、音频断流或续航。

## 第二阶段 · 初代 AP80 内存盘内核

在 home 目录执行以下命令。第一行独立构建 X1000 内核，第二行需要前一阶段生成的 Malta 内核，仅测试诊断程序。

```sh
bash kernel/board/build.sh /tmp/ap80-lab
bash kernel/board/smoke.sh /tmp/ap80-lab /tmp/ap80-kernel-run/malta
python3 kernel/board/verify.py --stock /path/to/extracted/iso > /tmp/ap80-stock.json
diff -u kernel/board/stock.json /tmp/ap80-stock.json
```

构建结果包括 ap80/vmlinux、ap80.bin、ap80/.config、System.map 和 SHA256SUMS。**仅用于实验，禁止直接刷写或替换 UIMAGE.BIN。** 构建脚本不修改 U-Boot、原固件及 rootfs。它使用单独的 AP80 板型，保留引导器传入的内存参数，禁用 MTD、MMC、USB 和挂起。24 MHz 外部晶振与 OST 时钟源沿用参考板设置，仍需实测。CFS 实验开关初始值为 0。

- 官方 2.3 的 UART2 使用 PC31 功能 1，只有一个引脚。早期日志仅尝试已初始化的 UART2，未验证串口接收。诊断程序通过控制台输出内核版本、可用内存和输入设备，阻塞读取 event0。四个低电平有效按键分别是 PB9 播放、PB28 下一曲、PB10 上一曲和 PB31 电源。电源键保留唤醒标记。滚轮尚未接入。
- 校验脚本用 SHA256 锁定两个原厂文件，再从解压的内核读取表格。stock.json 中 buttons 对应 SDK 的 gpio_keys_button 字段顺序，mux 为名称、端口编号、功能、掩码，i2c 为名称、十六进制地址、IRQ。display 为名称、刷新率字段、宽、高、像素时钟周期（ps）。刷新率字段为 0，不能据此推断实际帧率。两种触控设备的登记信息不能确定实机型号。
- partitions 为名称、起点、长度（字节），末项长度 0 保留原值。默认 U-Boot 从 3 MiB 偏移读 4 MiB，内核分区为 6 MiB。还需核对实机启动日志、/proc/cmdline、/proc/meminfo 和 /proc/mtd。默认 mem=32M 不能确定实际物理容量。不要依据默认值修改内存或分区。
- 构建结束时自动对比链接产物中的四条按键记录及唯一的 UART2 复用项，同时验证 CFS 默认值和内置诊断程序。Malta 没有 AP80 外设，该配置下 devtmpfs 和 event0 缺失属预期。验证实机串口、时钟和内存后，再逐项接入供电、显示、触控、音频与存储。

## 第三阶段 · 按键驱动、SLCD 诊断与 U-Boot RAM 版

**仅供实验，不可刷入。** 原厂 2.3 只有编译后的内核和 U-Boot，提取方法见 board/verify.py。新代码基于上文的君正内核和 [U-Boot 2013.07 源码](https://github.com/Ingenic-community/uboot-xburst/tree/1060b5162e231fc795d18e481a82536922ed9d82)。官方 UBOOT.BIN 的板名字符串为 n3pro，含 DDR 64M 参数切换提示，不能只凭默认 bootargs 判断内存。

### 驱动依据和限制

- [X1000/E 数据手册](https://github.com/Ingenic-community/datasheets/blob/91be0d800c0626618443f64c16fec36038445456/X/X1000_DS.pdf) 的型号表区分 X1000 的 32 MB 与 X1000E 的 64 MB LPDDR。引脚表列出了 PB9、PB10、PB28、PB31 及 SLCD 引脚。PB28 兼作 BOOT_SEL0，驱动仅在 Linux 启动后配置输入。
- board/ap80-keys.c 替换 gpio-keys。复用官方 4 条记录及其零消抖设置，在片上 GPIO 双边沿中断中直接上报 EV_KEY，无独立线程或轮询。双边沿由 SDK 的 GPIO 中断控制器模拟。需实测机械抖动和快速连按。当前禁用挂起，PB31 唤醒标记仅作记录。
- [X1000/E 编程手册 2016-12-26](https://github.com/Ingenic-community/datasheets/blob/91be0d800c0626618443f64c16fec36038445456/X/X1000_PM_20161226.pdf) 第 4 章及 CLKGR、LPCDR 寄存器表用于 board/ap80-slcd.c。诊断程序读 /proc/ap80_slcd，在 CLKGR[23] 或 LPCDR[26] 置位时跳过 LCDC。其余情况下只读取控制器状态，不清中断。MCTRL[8] 为 NOT_USE_TE，取反后显示为 te_wait。官方 SLCD 的 B 组掩码 0x160000 不含 PB19，无法确认实际接线。EOF 和 BUSY 快照不能计算 FPS 或吞吐率。尚无面板上电、复位、DMA 提交或 framebuffer 接管功能。

### 裁剪与复现

在 home 下运行。依赖同上，U-Boot 归档可用 UBOOT_ARCHIVE 指定绝对路径。

```sh
python3 kernel/board/test-drivers.py
bash kernel/board/build.sh /tmp/ap80-board3
bash kernel/uboot/build.sh /tmp/ap80-boot3
python3 kernel/uboot/pair.py /tmp/ap80-board3 /tmp/ap80-boot3
bash kernel/board/smoke.sh /tmp/ap80-board3 /tmp/ap80-kernel-run/malta
```

- ap80-ram-stage2.bin 仅含 U-Boot proper，依赖前级已初始化 DRAM、时钟、引脚和 UART2。无 SPL、DDR 训练、PLL 重设、NAND、MMC、USB、网络、LCD 初始化或持久化环境。没有读取固件分区或恢复镜像的路径，不能替换原厂引导器。
- 实验规划限定低 32 MiB。链接入口 0x80100000，U-Boot 先搬移至高端，bootm 预期 RAM 0x80600000 已有 ap80-lab.uImage，解压目标 0x80010000 覆盖原始引导器位置。打包脚本从 ELF 提取新入口，检查压缩输入与内核范围、校验和及解压结果。尚未确认前级驻留区、屏幕缓冲区、缓存一致性和搬移过程。不要在未知内存布局下直接加载。
- 模拟测试只覆盖 C 函数逻辑及 Malta 上的诊断程序。Malta 缺少 /proc/ap80_slcd 和按键设备。构建时旧链接脚本仍有 RWX 段警告。上板前应核对原厂串口启动日志、实际内存保留范围及可用恢复途径。

## 第四阶段 · PB19 同步采样、SSD2805 热初始化与存储核对

**两个版本都只能用于 RAM 实验，不能刷入。** 内核构建现在需要原厂 2.3 包。默认读取仓库 firmware/official/2.3/update.upt，也可以把 AP80_STOCK 指向原包绝对路径或含 UIMAGE.BIN 的目录。构建时校验镜像 SHA256，再从解压后的偏移 0x4bccc4 提取 341 个操作，链接后校验整表。实验包不含原厂 UPT。

### 显示

原厂 Linux 入口 0x80019828 附近引用 lcd vsync 字符串，申请 GPIO 51，转换成 IRQ 并以标志 1 注册上升沿中断。PB19 走 GPIO 路径，和 SLCD 的硬件 TE 等待配置要分开检查。

- 默认引导器不请求 PB19，也不发送屏幕命令。TE 版增加 ap80_display=te，临时申请 PB19 输入，累计 31 个上升沿，报告 30 个周期的均值。最多等待 1.5 秒，然后释放中断和 GPIO。没有永久采样线程。中断延迟会影响结果。TE 频率不能代替 DMA 完成率或 UI 帧率。
- 另有实验参数 ap80_display=warm，发布的两个引导器都不设置它。它要求前级已正确配置电源、复位、读脚、总线复用与时钟，只接受 SLCD 使能、单次寄存器模式、DMA 关闭及兼容的 16 位并口配置。每次等待 BUSY 最多约 2 ms。123 条命令、212 条数据、6 条延时共请求等待 98 ms。失败时中止，不会回滚已发出的命令。未验证冷启动和供电时序，实机确认前不要开启。
- 本阶段没有提交 DMA 描述符。display-log.py 解析串口中的 PB19、FID0 和 CMD0，按手册及 SDK 区分命令和像素描述符。像素字数只能说明与某种紧排格式相符，不能确定实际像素格式。

### DDR 和闪存

两阶段均打印 DDR CFG、DMMAP0 和 DMMAP1，不重配内存。storage.py 依据编程手册第 9 章解码 CS0 单片 16 位 LPDDR，交叉检查几何容量和低地址映射。脚本只处理已知映射，不会据此放开 32 MiB 限制。

原厂 U-Boot 在 0x532cc 的表列出 13 条候选记录，页大小均为 2048 字节，擦除块均为 128 KiB。OOB 为 0 时标为未知。0x537e0 的三分区表将 kernel 放在 1 MiB，rootfs 放在 9 MiB。实际默认启动命令从 3 MiB 读内核，与 Linux 六分区表相符。三分区表可能是未使用的参考数据。需要实机 NAND ID、/proc/mtd、坏块及 ECC 信息才能确定驱动和恢复路径。

### 复现

在 home 下执行。串口日志的两条解析命令需要实测文件。测试程序中的 60 Hz 和内存样例均为合成数据。

```sh
python3 kernel/board/test-panel.py
python3 kernel/board/test-logs.py
python3 kernel/board/test-drivers.py
bash kernel/board/build.sh /tmp/ap80-board4
bash kernel/uboot/build.sh /tmp/ap80-monitor4
DISPLAY_TEST=te bash kernel/uboot/build.sh /tmp/ap80-monitor4-te
python3 kernel/uboot/pair.py /tmp/ap80-board4 /tmp/ap80-monitor4
python3 kernel/uboot/pair.py /tmp/ap80-board4 /tmp/ap80-monitor4-te
python3 kernel/board/storage.py --log serial.txt
python3 kernel/board/display-log.py serial.txt
```

## 第五阶段 · TE 驱动的 SLCD 双缓冲测试

**仅供 RAM 实验，不能刷入。** 本阶段新增的 dma 引导器会写 LCD 控制器。默认 off 引导器不启用显示测试，te 引导器只采样 PB19。三者共用同一内核。没有切换原厂播放器的显示路径，也没有注册可供 UI 使用的 /dev/fb0。

- 依据 X1000/E 编程手册 4.4.12 和 SDK drivers/video/jz_fb_v13/jz_fb.c 的八字描述符，两个独立缓冲区各保存命令描述符、像素描述符、写显存命令及 360 × 480 个 32 位像素。每帧像素 691200 字节。MIPS 页分配器按阶分配，两块实际共占约 2 MiB。仅在显式启用 dma 时分配。
- 需要前级已完成屏幕供电、复位、初始化及复用配置，且前级已停止提交帧并交出控制器。代码检查时钟、SLCD 模式、新描述符格式、单次 DMA、16 位并口及空闲标志，无法通过寄存器判断其他软件是否已交出控制器。未确认这些条件前不要上板运行。驱动不会强行接管正在传输的 DMA。
- 预先绘制两个略有差异的渐变测试图。每次 PB19 上升沿确认上一帧的 EOF、FID0 和空闲状态，未完成则跳过，确认完成后切换另一块。目标是完成 60 帧，最多等待 180 个上升沿或 3 秒。没有额外刷新线程。测试结束后恢复 DA0，但不恢复原画面。若无法确认硬件已停止访问，保留两块内存直到复位。
- 串口 elapsed_us 从第一次提交计至最后一次确认，确认发生在 TE 上升沿。display-log.py 仅在完整成功时输出确认帧率。它包含等待下一次 TE 的时间，不能换算成 DMA 总线峰值，也不能代表播放器 UI 实测帧率。
- 遇到超时或帧编号不匹配时，应先核查串口的 MCTRL、FID0、CMD0、DMA 结果和 PB19 波形。不要跳过所有权检查。控制器对单次命令链的实际处理及帧号锁存仍需实机验证。

在 home 下沿用第四阶段的内核构建步骤，使用空目录生成新的内核，再执行以下命令。示例中的 /tmp/ap80-board5 为新的内核构建目录。

```sh
python3 kernel/board/test-dma.py
python3 kernel/board/test-logs.py
DISPLAY_TEST=dma bash kernel/uboot/build.sh /tmp/ap80-monitor5-dma
python3 kernel/uboot/pair.py /tmp/ap80-board5 /tmp/ap80-monitor5-dma
```

### NAND 离线识别

storage.py 的 --id 接收已采集、去除 dummy 字节的十六进制 ID。--c0 仅适用于已开启片内 ECC 且执行过读页的状态寄存器。参照锁定版本 U-Boot 中的 gd_nand.c 和 winbond_nand.c，对 EF:AA:21、C8:D1 和 C8:B1 的部分状态进行分类。EF:AA 两字节只能筛选候选项。未确认的编码返回 unknown。示例为模拟输入，不代表 AP80 实机型号。

```sh
python3 kernel/board/storage.py --id ef:aa:21 --c0 0x10
```

工具不会向 NAND 发送命令，不处理坏块，也不会启用闪存写入。

## 第六阶段 · 13 个 NAND 条目的只读适配

**仅限 RAM 验证，禁止刷入。** 默认 off 不访问 SFC。monitor 在 U-Boot 搬移后的 misc_init_r 中读取 NAND，kernel 在 Linux late_initcall 中执行同一套读取代码。两个选项独立，均只从 RAM 启动实验内核，不执行从 NAND 读出的代码。此阶段没有启用 MTD、UBI 或 flash 写操作。

### 硬件依据与覆盖

board/storage.py 校验 2.3 原厂 UBOOT.BIN 和 UIMAGE.BIN 的 SHA256。前者偏移 0x532cc 有 13 条，后者解压后 0x4b8010 有 9 条，其中 C8:D1 重复一次。两表共有的 8 个 ID 校验页大小、OOB、擦除块大小和容量。关联键沿用原厂编号，不能把每个两字节键都当作完整 JEDEC ID。统一为 2 KiB 页、128 KiB 擦除块。容量单位为 MiB，OOB 单位为字节。

|原厂键|U-Boot 标识|容量|OOB|C0 状态处理|
|---|---|---:|---:|---|
|C8:F1|GD5F1GQ4U|128|64|两位|
|C8:F2|GD5F2GQ4U|256|64|两位|
|C8:F4|GD5F4GQ4U|512|64|两位|
|C8:D1|GD5F1GQ4UBYIG|128|128|两位，不推断纠错位数|
|EF:AA|W25N01GVxxIG|128|64|要求 EF:AA:21，保留编码报未知|
|B1:48|GD5F1GQ4U|128|128|兼容 C8:B1:48，三位|
|A1:E1|PN26G01AWSIUG-1Gbit|128|128|两位|
|C9:51|QPSYG01AW0A-A1|128|128|未知|
|B2:48|GD5F2GQ4UCY1G|256|128|兼容 C8:B2:48，部分三位编码|
|9B:12|ATO25D1GA|128|64|两位，保留编码报未知|
|E5:71|DS35Q1GA|128|64|两位，保留编码报未知|
|BF:21|JSC|128|64|未知|
|C8:B1|GD5F1GQ4U|128|128|部分三位编码，优先匹配长 ID|

F1/F2/F4 在原厂表的 OOB 项为 0，采用 [Linux v6.14 的 GigaDevice 表](https://github.com/torvalds/linux/blob/v6.14/drivers/mtd/nand/spi/gigadevice.c) 的 64 字节布局。另参考同目录 ato.c、paragon.c、[Dosilicon DS35Q1GA](https://github.com/torvalds/linux/blob/4282ca8931bb8199f569bb2bb46752b22b6b31f4/drivers/mtd/nand/spi/dosilicon.c)、君正 U-Boot 的 drivers/mtd/devices/nand_device 和 X1000/E 编程手册 10.7、10.8 节。OOB 仅作参数核对，本次不读写 OOB。C8:B1、B2:48 的 1 至 4 编码保留为未知。未知状态单独计数，不能据 CRC 一致宣称无位翻转。

### 读取和验证

- 仅在前级已独占交出 SFC、时钟运行、PA26 至 PA31 为功能 1、控制器空闲且中断已屏蔽时尝试。继承时钟、时序和复用，不重设芯片。若 Linux 关闭了时钟，kernel 可能返回 -EAGAIN。引导器版可以在更早阶段观察。硬件交接和实际型号尚未上板确认。
- 唯一命令为 9F 读 ID、0F 读状态、13 页加载和 03 读缓存。标准单线 PIO 从列零读整页。两种 ID 时序各读两遍，拒绝不一致或相互冲突的候选。检查 B0 的 ECC 和 OTP 位，不主动改写配置。超时停止本次校验。读页会改变 NAND 的易失缓存，不能与其他控制器用户并发运行。
- 从物理地址 3 MiB 开始连续读取，限制在原厂 4 MiB 读取窗口内。先核验 uImage 头 CRC32，再按声明长度流式核验内容 CRC32。没有自动跳过坏块或尝试其他分区。实机存在重映射、坏块、不同镜像或读时序不兼容时可能校验失败，失败不代表闪存损坏。CRC 校验也不能证明镜像来源。
- 日志中 corrected 和 unknown 为页数。result=0 表示两个 CRC 均通过。超时、ID 冲突、ECC 不可纠正、控制器不可用等情况保留错误码。用 storage.py --log 解析串口记录。日志解析会把按小端打印的原始 ID 恢复为线序。

### 复现

在 home 下执行，计算机上的模拟测试还需要 zlib 开发头。AP80_STOCK 可指定原厂 update.upt 的绝对路径或含 UBOOT.BIN 和 UIMAGE.BIN 的目录。

```sh
python3 kernel/board/test-nand.py
python3 kernel/board/test-logs.py
bash kernel/board/build.sh /tmp/ap80-board6
NAND_TEST=monitor bash kernel/uboot/build.sh /tmp/ap80-boot6-monitor
NAND_TEST=kernel bash kernel/uboot/build.sh /tmp/ap80-boot6-kernel
python3 kernel/uboot/pair.py /tmp/ap80-board6 /tmp/ap80-boot6-monitor
python3 kernel/uboot/pair.py /tmp/ap80-board6 /tmp/ap80-boot6-kernel
python3 kernel/board/storage.py --log serial.txt
```

test-nand.py 使用模拟控制器运行驱动中的实际 C 函数，将用户提供的 2.3 内核镜像放在模拟 NAND 的对应位置。每种配置读取 1223 页，另测 ID 不稳定、超时、FIFO 错误、ECC 禁用、不可纠正错误、地址越界、非法命令及头部和内容损坏。测试不能验证实际接线、SFC 时序或不同芯片的电气特性。

## 第七阶段 · rootfs 分区只读 MTD、UBI 与 UBIFS

**此包只用于 RAM 实验，禁止刷入。** 新增的 root 引导器通过 ap80_nand=root 和 ubi.mtd=ap80-root 选择此路径。内核包含通用 MTD、UBI、UBIFS、LZO 和 zlib。默认 off 和显示测试模式不注册 AP80 闪存设备。monitor 和 kernel 仍只核对第六阶段的 uImage 窗口。root 模式只暴露原厂 Linux 分区表中的 rootfs，物理范围为 [16 MiB, 80 MiB)。核实实机布局、时钟和总线交接前不要在设备上启用。

- 以 2048 字节为单位读取，分区共 512 个 128 KiB 擦除块。对每块前两页检查 OOB 首字节，任意非 FF 标记均按坏块处理。该策略需在各实物型号上核对。缓存已成功检查的结果，传输错误不缓存。驱动不压缩物理偏移，由 UBI 管理逻辑块映射。没有擦除、编程、写 OOB 或标坏回调。
- C9:51 和 BF:21 保留 ID 识别，因缺少可靠的 ECC 规则，拒绝注册 MTD。其他 11 项仍需通过前级时钟、引脚、总线空闲、ECC 启用及非 OTP 检查。数据页遇到未知 ECC 编码或不可纠正错误即返回失败。已纠正计数按页统计，不能当作精确翻转位数。
- 内核初始化顺序为 MTD 核心、AP80 分区注册、UBI 挂接。诊断程序使用 chk_data_crc、只读、禁止执行、禁止设备节点、禁止提权选项将 ubi0:rootfs 挂在 /stock，核验只读标志并检查 linuxrc 目录项。PID 1 保留在内存盘，不执行原系统程序。AP80 NAND root result=0 只表示 MTD 注册成功，挂载结果另见 AP80 UBIFS mounted read-only。CRC 检查在读取相应数据时触发。
- 实验内核依赖前级已初始化、独占交出的 SFC，若时钟已关闭会返回错误。只读启动不恢复坏块表或修复损坏卷。没有连接实机验证 NAND 时序、OOB、电源管理及实际 rootfs 内容。

在 home 下复现，需要第六阶段的工具、mkfs.ubifs、ubinize 和 qemu-system-mipsel。

```sh
python3 kernel/board/test-mtd.py
python3 kernel/board/test-nand.py
bash kernel/board/build.sh /tmp/ap80-board7
NAND_TEST=root bash kernel/uboot/build.sh /tmp/ap80-boot7-root
python3 kernel/uboot/pair.py /tmp/ap80-board7 /tmp/ap80-boot7-root
bash kernel/board/ubi/malta.sh /tmp/ap80-test7
python3 kernel/board/storage.py --log /tmp/ap80-test7/malta/root.log
```

Malta 测试使用同一个 MTD 适配层和 SDK 文件系统栈。底层由模拟 NAND 提供 64 MiB 分区，PEB 1 第二页和 PEB 3 第一页带坏块标记。测试卷使用自建的小型文件系统。正常测试检查 510 个好块、2 个坏块、读取标记文件和只写打开返回 EROFS。反例仅在独立的模拟器 ELF 副本中破坏一个数据字节，要求 UBIFS 报 CRC 错误且不出现通过标记。Malta 没有 AP80 屏幕与按键，日志中相关节点缺失符合预期。

## 阶段 8　只读 NAND 启动选择实验

从 home 目录执行。chain 仅用于已初始化 DDR、UART2 的 RAM 二级引导实验。必须预载同一构建的 ap80-lab.uImage 到 0x80600000，二级引导地址为 0x80100000。不要把二级引导写进闪存。此模式不含 SPL、DDR 训练、持久化环境或写入 NAND 的命令。

```sh
bash kernel/board/build.sh /tmp/ap80-board8
AP80_LAB=/tmp/ap80-board8 NAND_TEST=chain bash kernel/uboot/build.sh /tmp/ap80-chain8
python3 kernel/board/test-nand.py /tmp/ap80-chain8/ap80-lab.uImage
```

构建脚本用同一份实验内核生成 uImage 和内置 SHA-256 摘要，再检查摘要确实存在于链接后的二级引导中。主机测试还需要 zlib 与 OpenSSL 开发头文件。每次重新构建内核都需要重新配对。

- 普通分区使用 [3,9) MiB，恢复分区使用 [9,16) MiB。按原厂启动命令分别限制逻辑镜像为 4、5 MiB。仅允许在当前分区内跳过坏块。每块 64 页，检查前两页的首个 OOB 字节。
- 暂存地址 0x80c00000，最多使用到 0x81100000 之前。检查页 ECC、uImage 头与载荷 CRC，再比对整个 uImage 的摘要。摘要只绑定本次实验镜像，不提供硬件信任根。C9:51 和 BF:21 暂停在识别阶段，其他型号遇到未知 ECC 状态也拒绝该镜像。
- 普通镜像损坏、超限、好块不足或摘要不匹配时尝试恢复分区。控制器超时直接退出。恢复镜像也必须与配对内核完全相同。只有通过检查且控制器释放成功才切换 bootcmd。原厂 2.3 及未配对恢复镜像都不会自动执行。
- 串口输出 AP80 chain result=0 source=NAND 表示选中 NAND 暂存镜像。source=RAM 表示保留预载路径。回退只覆盖进入 bootm 前的选择过程，不能处理内核跳转后的死机。原厂设备没有配对 NAND 镜像时预期走 RAM。
- 本阶段用原厂 2.3 内核和模拟恢复分区测试。没有独立原厂恢复镜像，也未验证实机 SFC 时序、板级交接或冷启动。
