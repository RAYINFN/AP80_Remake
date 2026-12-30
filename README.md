# AP80 固件 3.1.2（非官方修改版）

[English](README.en.md)

适用于 Hidizs AP80（初代，480×360 屏幕），以官方 2021-01-20 固件为基础修改。界面全部重写，恢复模式也换成了新的；内核、引导程序和解码播放部分仍是官方的。

<p align="center"><img src="docs/img/ap80-welcome-zh.png" width="300"> <img src="docs/img/ap80-playing.png" width="300"></p>

> 本文截图来自电脑上的模拟环境，歌曲是测试文件，电量是模拟值，机身外框为示意图。

- [与官方原版的区别](#与官方原版的区别)
- [安装](#安装)
- [使用源码](#使用源码)
- [说明](#说明)

## 与官方原版的区别

| | 官方原版 | 本固件 |
|:--|:-:|:-:|
| 主界面 | <img src="docs/img/orig-home.png" width="200"> | <img src="docs/img/home.png" width="200"> |
| 歌曲列表 | <img src="docs/img/orig-songs.png" width="200"> | <img src="docs/img/songs.png" width="200"> |
| 播放页 | <img src="docs/img/orig-play.png" width="200"> | <img src="docs/img/play.png" width="200"> |
| 系统设置 | <img src="docs/img/orig-settings.png" width="200"> | <img src="docs/img/settings.png" width="200"> |
| 快捷菜单 | <img src="docs/img/orig-centre.png" width="200"> | <img src="docs/img/centre.png" width="200"> |
| 首次开机 | <img src="docs/img/orig-lang.png" width="200"> | <img src="docs/img/lang.png" width="200"> |

### 显示与操作

- 60 Hz 刷新与防撕裂
- 全新界面与过渡动画
- 黑、白主题色
- 苹方字体
- 下拉快捷菜单
- 侧边音量条
- 新锁屏
- 首次开机引导

<p align="center"><img src="docs/img/settings_w.png" width="200"> <img src="docs/img/songs_w.png" width="200"> <img src="docs/img/display.png" width="200"> <img src="docs/img/sound.png" width="200"></p>

### 音乐

- 新播放页
- 滚动歌词
- 播放队列
- 插卡自动后台扫描
- 蓝牙接收时显示歌曲信息并控制手机播放

<p align="center"><img src="docs/img/lyrics.png" width="200"> <img src="docs/img/queue.png" width="200"></p>

### 新增功能

- 文件管理
- 任务管理器
- 自定义壁纸
- 主界面图标排序
- 拼音输入法
- 存储页面
- 电池页面
- USB 串口调试
- 修改蓝牙设备名称
- 关机/重启菜单

<p align="center"><img src="docs/img/files2.png" width="200"> <img src="docs/img/tasks.png" width="200"> <img src="docs/img/book.png" width="200"></p>

### 系统

- 新恢复模式
- 升级时保留内部存储
- 内存优化

<p align="center"><img src="docs/img/recovery.png" width="200"></p>

### 去掉的功能

- 计步器
- 炫彩主题


## 安装

> **有风险**：这是非官方固件，刷写失败可能导致无法开机。请自行承担风险，并先把电量充到 50% 以上。

安装包 `update.upt` 不在本仓库里，因为其中包含官方固件和商业字体。请按[使用源码](#使用源码)用官方更新包自己生成，结果在 `/home/claude/fw/out/update.upt`。

1. 准备一张 FAT32 格式的 microSD 卡，把 `update.upt` 放到根目录，文件名不要改。
2. 把卡插入播放器，按当前系统选择：
   - **官方固件**：系统设置 → 系统升级 → TF卡升级，确认升级。
   - **本固件的旧版本**：系统设置 → 系统升级与重置 → 系统升级，核对版本后确认。
3. 播放器会重启进入更新界面。看到进度走完并自动重启之前，不要关机，也不要拔卡。
4. 第一次开机按引导选择语言和主题色。

注意：

- 从**官方固件**升级时，官方更新程序会清空内部存储（设置、收藏、歌单等）。SD 卡里的文件不受影响，但仍建议先备份。
- 从本固件的旧版本升级时，内部存储会保留。
- 更新后可在“系统设置 → 关于”查看版本。

**恢复官方固件**：把官方的 `update.upt` 放到卡的根目录，用同样的方法升级。恢复模式会保留为新版，因为官方更新包里不含恢复模式。这一步没有在真机上验证过。

## 使用源码

需要 Ubuntu 24.04 x86-64（实体机、虚拟机或 WSL2）和 root 权限，约 2 GB 空闲空间。

### 安装环境

仓库里只有我们自己的源码、补丁和相对官方系统的差异数据，不含官方固件和苹方字体。需要自己准备：

| 文件 | 说明 |
|---|---|
| 官方 `update.upt` | Hidizs AP80 的 2021-01-20 版本，脚本会核对 |
| 苹方字体 | 一个文件夹，内有 `PingFang-Medium.ttf` 和 `PingFang-Bold.ttf` |
| 官方恢复分区镜像（可选） | 设备上 `/dev/mtd3` 的完整内容，7340032 字节，必须在换成新恢复模式之前导出。没有它就不能生成新的恢复模式，更新包里只含系统 |

```bash
git clone https://github.com/RAYINFN/AP80_Remake.git
cd AP80_Remake
sudo bash setup.sh 官方/update.upt 苹方字体文件夹 [恢复分区镜像]
```

`setup.sh` 会安装依赖，把 `home/` 复制到 `/home/claude`，用官方固件生成修改后的系统，再准备模拟器和虚拟机。脚本里写的是固定路径，所以必须放在这里；该目录已在使用时会停下，不会覆盖。请在 Linux 自己的磁盘上操作，不要放在 `/mnt/c` 下。以下命令都以 root 执行。

### 目录

| 目录 | 内容 |
|---|---|
| `ui/` | 界面源码（C），编译成 `libfbfast.so`，由播放器启动时加载 |
| `src/` | 其他程序：`lcdctl.c` 屏幕同步与开机转圈，`avshim.c` 蓝牙歌曲信息，`mkwall.sh` 编译图片转换程序 |
| `rec/src/` | 恢复模式源码 |
| `fw/system.zst` | 修改后的系统相对官方系统的差异 |
| `fw/new/` | 安装后生成：当前系统的完整根文件系统，改系统文件就改这里 |
| `fw/iso/` | 安装后生成：官方更新包的内容 |
| `fw/PATCHES.txt` | 对两个官方程序所做的字节修改 |
| `emu/` | 界面模拟器和测试脚本 |
| `vm/` | 整机虚拟机：内核加完整系统，内存 64000 KB |
| `rec/vm/` | 恢复模式虚拟机：模拟闪存分区和 SD 卡 |
| `k/` | 虚拟机内核、配置和补丁 |
| `fonts/`、`ime/` | 字体和拼音词库的生成脚本 |
| `tools/` | 反汇编、比较、给截图套机身外框等小工具 |

界面源码的入口：

| 文件 | 内容 |
|---|---|
| `render.c` `glyph.c` `icons.c` | 渲染器、文字、图标 |
| `movie.c` | 页面切换和解锁动画 |
| `ui.c` `dialog.c` `ime.c` | 控件与页面、弹窗、输入法 |
| `shell.c` `home.c` | 状态栏、快捷菜单、音量条、锁屏，主界面 |
| `app_*.c` | 各个应用 |
| `song.c` `sys.c` `back.c` `loop.c` | 播放控制、系统功能、与官方播放器程序的衔接 |

### 编译界面并在模拟器里运行

```bash
cd /home/claude/ui
bash go.sh                     # 编译并装入 fw/new 和模拟器，没有输出就是成功

cd /home/claude/emu
bash setup.sh                  # 电脑每次重启后运行一次
bash run.sh demo 45            # 运行 demo.py，最长 45 秒
```

截图在 `/tmp/wd`，播放器日志在 `/tmp/p.log`，日志里的 `SIG` 表示崩溃。`lib.py` 提供 `tap`、`drag`、`path`、`key`、`shot`、`card`、`plug` 等函数，照着 `demo.py` 写脚本即可。

```bash
bash run.sh fuzz 135                              # 随机操作两分钟
bash setup.sh orig; bash run.sh orig_demo 60 orig # 运行官方原版界面，用于对比
```

调试时可用 `UX=-DDBG bash go.sh`（带测试命令）或 `UX=-DPROF bash go.sh`（输出每帧耗时）。发布前必须再运行一次不带参数的 `go.sh`。

### 打包更新包

```bash
bash /home/claude/fw/build.sh 1       # 生成 fw/out/update.upt，并解包核对
```

改版本号的位置：`ui/sys.h` 的 `VERSION`、`fw/new/etc/ap80_version`、`fw/new/usr/bin/usbdebug.sh`、`fw/out/iso/modver.txt`。

### 在虚拟机里测试整个系统

```bash
cd /home/claude/vm
bash mk.sh /home/claude/fw/out/v1/SYSTEM.UBI 428 500
python3 first.py               # 走完首次开机引导
python3 mem.py                 # 边播放边查看内存
```

### 恢复模式

需要安装时提供了官方恢复分区镜像。

```bash
cd /home/claude/rec/src
bash mk.sh && python3 mkrec.py ../mtd3.bin recovery ../rd/lib ../recovery.bin

cd ../vm                       # 在装有官方固件的模拟闪存上完整更新一次
cp nand0.img nand.img
mcopy -o -i sd.img ../../fw/out/update.upt ::/update.upt
bash run.sh prep,mark "" 330   # EXIT 40 表示更新成功
```

## 说明

- 模拟器和虚拟机比真机快，不能用来判断帧率和触摸手感。蓝牙连接、收音机和实际音质也只能在真机上测试。
- 不要在电脑上直接运行固件里的程序，请使用这里的脚本，它们会先做隔离。
- 这不是 Hidizs 或 HiBy 的官方固件，与两家公司无关。官方固件、苹方字体和第三方库的版权归各自所有者。用它们生成的更新包请只供自己使用，不要公开分发。
- 本仓库自己的代码采用 [MIT 许可](LICENSE)，第三方代码按各自的许可。
- 用到的第三方代码：stb（MIT / 公有领域）、libjpeg-turbo（BSD / IJG）、jieba 与 pypinyin 词库（MIT）、Linux 内核（GPL-2.0）。
