# AP80 firmware 3.1.2 (unofficial)

[中文](README.md)

For the Hidizs AP80 (first generation, 480×360 screen), based on the official firmware of 20 January 2021. The interface has been rewritten and the recovery mode replaced. The kernel, boot loader and playback engine are still the official ones.

<p align="center"><img src="docs/img/ap80-welcome-en.png" width="300"> <img src="docs/img/ap80-playing.png" width="300"></p>

> The screenshots come from an emulator on a PC. The songs are test files, the battery level is simulated, and the body around the screen is only a sketch.

- [What is different from the official firmware](#what-is-different-from-the-official-firmware)
- [Installation](#installation)
- [Using the source](#using-the-source)
- [Notes](#notes)

## What is different from the official firmware

| | Official | This firmware |
|:--|:-:|:-:|
| Home screen | <img src="docs/img/orig-home.png" width="200"> | <img src="docs/img/home.png" width="200"> |
| Songs | <img src="docs/img/orig-songs.png" width="200"> | <img src="docs/img/songs.png" width="200"> |
| Now playing | <img src="docs/img/orig-play.png" width="200"> | <img src="docs/img/play.png" width="200"> |
| Settings | <img src="docs/img/orig-settings.png" width="200"> | <img src="docs/img/settings.png" width="200"> |
| Quick menu | <img src="docs/img/orig-centre.png" width="200"> | <img src="docs/img/centre.png" width="200"> |
| First start | <img src="docs/img/orig-lang.png" width="200"> | <img src="docs/img/lang.png" width="200"> |

### Display and controls

- 60 Hz refresh without tearing
- New interface with animations
- Black and white themes
- PingFang font
- Pull-down quick menu
- Volume bar at the side
- New lock screen
- First-start guide

<p align="center"><img src="docs/img/settings_w.png" width="200"> <img src="docs/img/songs_w.png" width="200"> <img src="docs/img/display.png" width="200"> <img src="docs/img/sound.png" width="200"></p>

### Music

- New playing page
- Scrolling lyrics
- Play queue
- Background scan when a card is inserted
- Song information and phone control as a Bluetooth receiver

<p align="center"><img src="docs/img/lyrics.png" width="200"> <img src="docs/img/queue.png" width="200"></p>

### New features

- File manager
- Task manager
- Custom wallpaper
- Rearrangeable home screen icons
- Pinyin keyboard
- Storage page
- Battery page
- USB serial console
- Bluetooth device name
- Power off / restart menu

<p align="center"><img src="docs/img/files2.png" width="200"> <img src="docs/img/tasks.png" width="200"> <img src="docs/img/book.png" width="200"></p>

### System

- New recovery mode
- Updates keep the internal storage
- Lower memory use

<p align="center"><img src="docs/img/recovery.png" width="200"></p>

### Removed

- Pedometer
- Colour themes


The interface is available in Chinese and English. With any other language selected, most of it appears in English.

## Installation

> **Risk:** this is unofficial firmware. A failed update can leave the player unable to start. You do this at your own risk. Charge the battery to at least 50% first.

The package `update.upt` is not in this repository, because it contains the official firmware and commercial fonts. Build it yourself from the official package as described in [Using the source](#using-the-source); you will find it at `/home/claude/fw/out/update.upt`.

1. Take a microSD card formatted as FAT32 and copy `update.upt` to its top folder. Keep the file name.
2. Insert the card and start the update from the firmware you have now:
   - **Official firmware:** Settings → Firmware update → Update via micro SD card, then confirm.
   - **An older version of this firmware:** Settings → Update and reset → System update. Check the versions and confirm.
3. The player restarts into the updater. Do not switch it off or remove the card until the update has finished and the player has restarted by itself.
4. At the first start, follow the guide to choose the language and theme.

Please note:

- When you update from the **official firmware**, its updater erases the internal storage (settings, favourites, playlists). Files on the SD card are not touched, but a backup is still a good idea.
- When you update from an older version of this firmware, the internal storage is kept.
- The installed version is shown in Settings → About.

**Going back to the official firmware:** put the official `update.upt` on the card and update in the same way. The new recovery mode stays, because the official package does not contain one. This step has not been tried on a real device.

## Using the source

You need Ubuntu 24.04 x86-64 (a PC, a virtual machine or WSL2), root access and about 2 GB of free space.

### Setting up

This repository holds only our own source, patches and the difference to the official system. It does not contain the official firmware or the PingFang fonts. You need to bring:

| File | Notes |
|---|---|
| Official `update.upt` | Hidizs AP80, version of 20 January 2021; the script checks it |
| PingFang fonts | A folder with `PingFang-Medium.ttf` and `PingFang-Bold.ttf` |
| Image of the official recovery partition (optional) | The whole of `/dev/mtd3` on the device, 7340032 bytes, saved before the new recovery was installed. Without it the new recovery cannot be built, and the update package contains only the system |

```bash
git clone https://github.com/RAYINFN/AP80_Remake.git
cd AP80_Remake
sudo bash setup.sh official/update.upt pingfang-folder [recovery-image]
```

`setup.sh` installs the dependencies, copies `home/` to `/home/claude`, makes the changed system out of the official one and prepares the emulator and the virtual machines. The scripts use this fixed path, so the files have to be there. If the folder is already in use, the script stops without overwriting anything. Work on a Linux file system, not under `/mnt/c`. Run all commands below as root.

### Folders

| Folder | Content |
|---|---|
| `ui/` | Source of the interface (C). It becomes `libfbfast.so`, which the player loads when it starts |
| `src/` | Other programs: `lcdctl.c` screen timing and start-up spinner, `avshim.c` Bluetooth song information, `mkwall.sh` builds the picture converter |
| `rec/src/` | Source of the recovery mode |
| `fw/system.zst` | The changed system as a difference to the official one |
| `fw/new/` | Made by the setup: the complete root file system. Change system files here |
| `fw/iso/` | Made by the setup: content of the official update package |
| `fw/PATCHES.txt` | Byte changes made to two official programs |
| `emu/` | Emulator for the interface, and test scripts |
| `vm/` | Virtual machine for the whole system: kernel, full system, 64000 KB of memory |
| `rec/vm/` | Virtual machine for the recovery mode, with simulated flash and SD card |
| `k/` | Kernel of the virtual machines, its configuration and patch |
| `fonts/`, `ime/` | Scripts that make the fonts and the pinyin dictionary |
| `tools/` | Small tools: disassembly, comparison, drawing the player around a screenshot |

Where to start in the interface source:

| File | Content |
|---|---|
| `render.c` `glyph.c` `icons.c` | Renderer, text, icons |
| `movie.c` | Page and unlock animations |
| `ui.c` `dialog.c` `ime.c` | Controls and pages, dialogs, keyboard |
| `shell.c` `home.c` | Status bar, quick menu, volume bar, lock screen; home screen |
| `app_*.c` | The programs |
| `song.c` `sys.c` `back.c` `loop.c` | Playback, system functions, connection to the official player program |

### Building the interface and running it in the emulator

```bash
cd /home/claude/ui
bash go.sh                     # builds and installs into fw/new and the emulator; no output means success

cd /home/claude/emu
bash setup.sh                  # once after every start of the PC
bash run.sh demo 45            # runs demo.py for at most 45 seconds
```

Screenshots go to `/tmp/wd` and the player's log to `/tmp/p.log`; `SIG` in the log means a crash. `lib.py` provides `tap`, `drag`, `path`, `key`, `shot`, `card`, `plug` and more. Use `demo.py` as a model for your own scripts.

```bash
bash run.sh fuzz 135                              # two minutes of random operation
bash setup.sh orig; bash run.sh orig_demo 60 orig # the original interface, for comparison
```

For debugging, use `UX=-DDBG bash go.sh` (test commands) or `UX=-DPROF bash go.sh` (time per frame). Before a release, run `go.sh` again without options.

### Making an update package

```bash
bash /home/claude/fw/build.sh 1       # makes fw/out/update.upt, then unpacks and checks it
```

The version number is in `ui/sys.h` (`VERSION`), `fw/new/etc/ap80_version`, `fw/new/usr/bin/usbdebug.sh` and `fw/out/iso/modver.txt`.

### Testing the whole system in the virtual machine

```bash
cd /home/claude/vm
bash mk.sh /home/claude/fw/out/v1/SYSTEM.UBI 428 500
python3 first.py               # goes through the first-start guide
python3 mem.py                 # memory use while playing
```

### Recovery mode

This needs the image of the official recovery partition from the setup.

```bash
cd /home/claude/rec/src
bash mk.sh && python3 mkrec.py ../mtd3.bin recovery ../rd/lib ../recovery.bin

cd ../vm                       # a complete update of simulated flash that holds the official firmware
cp nand0.img nand.img
mcopy -o -i sd.img ../../fw/out/update.upt ::/update.upt
bash run.sh prep,mark "" 330   # EXIT 40 means the update succeeded
```

## Notes

- The emulator and virtual machines are faster than the player, so they say nothing about frame rate or touch response. Bluetooth connections, the radio and sound quality can only be tested on a real device.
- Do not run programs from the firmware directly on your PC. Use the scripts here, which isolate them first.
- This firmware is not made or supported by Hidizs or HiBy. The official firmware, the PingFang fonts and the third-party libraries belong to their owners. Packages built with them are for your own use; please do not publish them.
- Our own code is under the [MIT license](LICENSE); third-party code keeps its own license.
- Third-party code: stb (MIT / public domain), libjpeg-turbo (BSD / IJG), word lists from jieba and pypinyin (MIT), Linux kernel (GPL-2.0).
