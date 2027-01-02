# AP80 4.2.3 开机图与恢复模式

开机第一屏、LCD 初始化、播放器启动和 recovery 刷写都使用 `home/ui/boot-logo.png`。只有 recovery 执行更新或重置时在图片下方显示 216 × 8 像素的矩形进度条。检测 SD 卡期间保持静态开机图，不做淡入淡出。超过 4 秒仍未检测到卡时，在标志下显示静态提示，继续等待插卡。普通启动只提交静态画面。关机和进入升级前的备份沿用原有提示。

## 安装与开机第一屏

1. 仅适用于原版 Hidizs AP80。先备份重要数据和原厂分区，核对升级包的 `SHA256SUMS`。本版会更新 Recovery，旧升级程序可能格式化内部存储。保持供电，写入时请勿关机或拔卡。
2. 将新版 `update.upt` 放到 SD 卡根目录，在系统设置中升级。此次升级由原先安装的 Recovery 执行，不修改 `mtd1`。如果只需要系统启动图和新版 Recovery，到此即可。
3. 更换第一屏需要本机原厂 `mtd1.bin` 完整备份（2,621,440 字节）。原件保存在电脑上，只将副本放到 SD 卡根目录。分区尾部有设备数据，不要使用他人的备份或在网上分享这个文件。
4. 升级成功回到系统后，暂停音乐，打开「设置 → 系统 → USB 模式 → 串口调试」。用电脑连接串口（115200），按回车。在 AP80 上运行以下只读检查。

```sh
ap80-logo check /mnt/sd_0/mtd1.bin
```

如果显示 `Original logo verified`，且希望更换第一屏，再运行下面的命令。该命令会检查 Recovery 版本、保存一次性请求，并立即重启到确认页。若提示需要 AP80-Recovery-3，请停止，说明新版 Recovery 没有安装成功。

```sh
ap80-logo request-install /mnt/sd_0/mtd1.bin
```

在「更换开机画面」页面选择「确认更换」。默认选项为「取消」。只有在设备上确认后才会写入。成功后设备自动重启，重新运行 `check` 应显示 `New logo verified`。完成后可切回原 USB 模式，将备份从卡上移走。

如需恢复原厂第一屏，请用同一份原机备份，在新版系统上执行以下命令并在设备上选择「确认恢复」。无需为了先前的报错执行此操作。

```sh
ap80-logo request-restore /mnt/sd_0/mtd1.bin
```

## 旧版报错与数据保护

官方 2.3 正常系统的 NAND 驱动默认保护前 16 MiB。即使 MTD flags 为 `0x400`，驱动也会在擦除前拒绝操作。若旧版显示 `Failed at 0x0`、`Rollback incomplete`，不要重复执行旧命令或改变写保护。只读比对如下。

```sh
cmp /dev/mtd1 /mnt/sd_0/mtd1.bin && echo MATCH
ap80-logo check /mnt/sd_0/mtd1.bin
```

`MATCH` 与 `Original logo verified` 表示完整分区与原厂备份一致，无需恢复。如有差异、读取失败或新操作报错，请停止，保留原始备份并记录串口输出。不要用通用整分区工具覆写。

新版系统工具只读访问 MTD。单独的写入程序只打包进 Recovery，使用标准 MTD 接口。它重新检查分区身份、原厂图像、尾部数据、擦除块大小、页大小及坏块，跳过相同的块，逐块读回，最后全分区比对。首次擦写失败即停止，不重复擦除。断电或硬件故障仍有损坏风险。

## 构建

从仓库的 `home` 目录运行，使用现有 4.2.3 交叉编译环境。新建输出目录，以下示例从 GitHub 的 main 分支取原厂镜像。构建脚本会校验该镜像的 SHA-256。已有本地镜像时也可直接指定路径。

```sh
work=$(mktemp -d)
git show origin/main:firmware/official/2.3/mtd3.bin > "$work/mtd3.bin"
bash rec/build.sh "$work/rec" "$work/mtd3.bin"
AP80_RECOVERY="$work/rec/recovery.bin" bash rootfs/build.sh "$work/sys"
```

升级包位于 `$work/sys/update.upt`。省略环境变量 `AP80_RECOVERY` 可构建不写 recovery 的常规升级包。打包沿用仓库 `fw/build.sh` 的 `splash` 配置段，目标为 `recovery`。原厂 recovery 内核仅更换 initramfs 及其长度，构建后检查镜像头、数据 CRC、内核其余内容和归档中的程序。

更换图案后运行 `python3 tools/pack-logo.py` 同步像素头文件。修改 recovery 文案后用 Pillow、rsvg-convert 和项目字体重新生成 `assets.h`。

```sh
(cd rec/src && PINGFANG="$PWD/../../.." python3 assets.py)
```

## 离线界面回归

以下测试使用 QEMU 用户模式检查菜单焦点、触控取消、首次进入确认页的默认项、两种像素布局及进度条，输出 360 × 480 BGRX 截图。不会访问设备分区。

```sh
mkdir "$work/screens"
REC_SRC="$PWD/rec/vm/screens.c" REC_LIB="$work/rec/lib" REC_OUT="$work/screens" bash rec/src/mk.sh
(cd "$work/screens" && qemu-mipsel -L "$work/rec" ./recovery)
```
