# 初代 Hidizs AP80 固件

[下载 V4.2.0 固件及 SHA256SUMS](https://github.com/RAYINFN/AP80_Remake/releases/tag/V4.2.0)。仅适用于初代 AP80。新版本未做真机刷写验证，升级前请备份内部存储并确认可用的恢复手段。

| 路径 | 用途 |
| --- | --- |
| `official/2.3/update.upt` | 上传的两个分卷解压所得官方原件。包内版本日期为 2021-01-20，供 setup.sh 使用。 |
| `experimental/audio-scheduling/update.upt` | 以仓库 4.1.2 系统为基础的调度测试版。保留原版内核和 U-Boot，未包含恢复分区。 |
| `experimental/rootfs-phase1/update.upt` | [精简 RootFS 实验版](../home/rootfs/history.md)，沿用音频调度版和官方内核，不含恢复分区。 |
| `experimental/rootfs-phase1b/update.upt` | [空闲调度实验版](../home/rootfs/history.md)，采用静态 UI 守护程序，沿用官方内核，不含恢复分区。 |
| `experimental/rootfs-phase2/update.upt` | [蓝牙接收优化版](../home/rootfs/history.md)，保留官方内核和 U-Boot，不含恢复分区。 |
| `experimental/rootfs-phase3/update.upt` | [蓝牙 PCM 和页面动画优化版](../home/rootfs/history.md)，保留官方内核和 U-Boot，不含恢复分区。 |
| `experimental/rootfs-phase4/update.upt` | [60 fps 目标帧调度版](../home/rootfs/history.md)，保留官方内核和 U-Boot，不含恢复分区。 |
| `experimental/rootfs-phase5/update.upt` | [独立 RootFS 实验版](../home/rootfs/README.md)，新编译 BusyBox 和播放器，保留官方内核和 U-Boot，不含恢复分区。 |
| `experimental/rootfs-phase6/update.upt` | [LCD 帧调度与诊断版](../home/rootfs/README.md)，保留官方内核和 U-Boot，不含恢复分区。 |
| `experimental/rootfs-phase7/update.upt` | [播放期间保留播放器后台](../home/rootfs/README.md)，保留官方内核和 U-Boot，不含恢复分区。 |
| `experimental/rootfs-phase8/update.upt` | [动画与图块绘制优化版](../home/rootfs/README.md)，沿用播放保护、官方内核和 U-Boot，不含恢复分区。 |

**测试版尚未在实体播放器上验证。** 上表 experimental 目录中的历史测试包版本号为 4.1.2，请按目录和校验值区分。进入对应目录执行 `sha256sum -c SHA256SUMS`。各目录的文件同名，不要混放。

## 重建早期音频调度版

在项目约定的 Linux 构建机上用官方包和仓库根目录的字体准备系统。确认 `/home/claude` 内是本分支的源码。仅运行 setup.sh 会得到差分包中的旧程序，还需重建并安装以下三个程序。音频库依赖见 `home/bt5/deps.sh`，还需 MIPS C++ 交叉编译器和匹配的 Linux UAPI 头文件。

```bash
set -e
cd /home/claude
bash bt5/deps.sh
bash ui/mk.sh
install -o 1001 -g 1001 -m 755 ui/ap80 bt5/apd/apd bt5/apbt/apbt fw/new/usr/bin/
bash fw/build.sh 1
```

本次在 Debian 13 的用户目录中使用 GCC 14、musl、仓库指定的 FFmpeg 和 FDK AAC 源码构建。使用交叉工具链的 Linux 头文件作为后备搜索路径。按原脚本的 tar 参数将所有者归一为 1001，校验原始归档后应用差分，打包时用 fakeroot 设置文件属主。构建时间和工具链版本会影响镜像哈希。

## 调度与回归测试

- PCM 输出沿用 SCHED_RR 20。本地解码请求 nice -2，扫描仍为 10。蓝牙接收缓冲低于 110 ms 时请求 nice -10，超过 170 ms 或停止后恢复 0。实际优先级取决于设备权限。
- 解码环形缓冲区填满后，每释放至少 8192 帧再唤醒解码线程。启动、切歌、跳转和欠载有独立的唤醒条件。FM 调谐和蓝牙封面线程按需运行。
- 蓝牙同速且相位对齐时直接复制中间帧，保留滤波历史。时钟漂移时继续使用原有 sinc 校正。88.2 kHz 及以上的 PCM 进程间传输每块最多 2048 帧，蓝牙发包仍按编码器帧计时。
- 在 AP80 上手动断开时，底层链路释放前显示“正在断开”。8 秒内拒绝该设备的自动回连，手动选择连接可提前解除限制。若底层链路确实仍在、音频未建立，保留原来的异常提示。
- 手机通过蓝牙向 AP80 播放时，由蓝牙服务在本机 DAC 上应用数字滤波器、声道平衡和音量。端口切换和声卡重开会重新加载滤波器。AP80 向蓝牙耳机发送时不经过本机 DAC，滤波器仍可预设，界面标为“仅本机”。
- UI 没有计时任务时等待输入，亮屏最迟 100 ms 检查一次后台状态。按键、触摸和动画仍可提前唤醒。

在独立 Linux 测试环境中进入 `home/bt5`，预先构建音频程序和依赖。播放测试使用 /tmp 下的固定套接字和模拟声卡，运行前退出其他 apd 和 apbt 实例。

```bash
set -e
mmcc -static -O2 -ffunction-sections -Wl,--gc-sections t/output.c -o /tmp/test-output -lm -pthread
qemu-mipsel /tmp/test-output
mmcc -static -O2 -Wl,--gc-sections t/roundtrip.c apbt/{enc,dec}.o apbt/{l_,e_}*.o fdk/libfdkenc.a -Lff/lib -lavcodec -lswresample -lavutil -lm -lpthread -o /tmp/test-codecs
qemu-mipsel /tmp/test-codecs
mmcc -static -D_GNU_SOURCE -O2 -ffunction-sections -Wl,--gc-sections,--wrap=mg_devs,--wrap=mg_drop t/bt_controls.c apbt/{out,card,dec,enc,src,mgmt,sdp,avrcp}.o apbt/{l_,e_}*.o fdk/libfdkenc.a -Lff/lib -lavcodec -lswresample -lavutil -lm -lpthread -o /tmp/test-controls
qemu-mipsel /tmp/test-controls
mmcc -static -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections t/cover.c -o /tmp/test-cover -pthread
qemu-mipsel /tmp/test-cover
python3 t/playback.py qemu-mipsel apd/apd
```

实机验证时请分别在 1 GHz 和 1.2 GHz 下对比本地播放、蓝牙接收和耳机发送。固定曲目、编码和采样率，同时滚动长列表、切换应用并触发扫描。记录断流、丢包、音画响应、各线程 CPU 时间和上下文切换。QEMU 回环不能验证射频、声卡、真实调度延迟或功耗。
