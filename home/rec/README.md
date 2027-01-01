# AP80 4.2.3 开机图与恢复模式

开机第一屏、LCD 初始化、播放器启动和 recovery 刷写都使用 `home/ui/boot-logo.png`。只有 recovery 执行更新或重置时在图片下方显示 216 × 8 像素的矩形进度条。普通启动只提交静态画面。关机和进入升级前的备份沿用原有提示。

## 安装与恢复

1. 仅适用于原版 Hidizs AP80。升级包会写入 recovery。先在电脑上保存原机分区备份和重要数据，确保电量充足并保持供电。旧版升级程序可能格式化内部存储。写入时请勿拔卡或断电。
2. 核对 `SHA256SUMS`，将 `update.upt` 放在 SD 卡根目录，从系统设置执行升级。第一次更新由当前安装的 recovery 执行。新界面在更新成功、下次进入 recovery 时生效。
3. 系统启动图随固件生效。U-Boot 读取的第一屏在独立的 `mtd1` 分区，其尾部有本机数据。升级包不写这个分区。要更换第一屏，请将**同一台机器的原厂完整备份** `mtd1.bin` 放到 SD 卡根目录，保留电脑上的原件。不要使用另一台机器的备份。
4. 将 USB 模式切换到“串口调试”，电脑连接设备串口（115200），按回车。以下命令在 AP80 的终端中执行。

```sh
ap80-logo check /mnt/sd_0/mtd1.bin && ap80-logo install /mnt/sd_0/mtd1.bin
```

显示 `New logo installed and verified` 后正常重启。可以再次运行 `check` 确认。完成后可将 USB 模式切回原设置，并从卡上移走备份。若检查失败请停止操作，保留备份并记录报错。

如需恢复原厂第一屏，使用同一份原机备份。此命令只恢复开机图。

```sh
ap80-logo restore /mnt/sd_0/mtd1.bin
```

工具要求 2.5 MiB 的 `logo` 分区、128 KiB 擦除块和 2048 字节页。它检查备份的原厂图像校验值、图像之后的全部数据及涉及的坏块。仅重写与目标不同的擦除块，保留最后一个块中图像之外的内容，逐块读回并比对整个分区。遇到擦写错误会尝试回滚，无法保证断电或 NAND 故障时恢复成功。不要用通用整分区刷写命令代替。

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
