"""Boot a UBIFS in an isolated copy of the repository's Malta VM."""
import argparse
from pathlib import Path
import socket
import sys
import subprocess as sp
import time

home = Path(__file__).resolve().parents[1]
if not __debug__:
    sys.exit("run without -O to enable assertions")
parser = argparse.ArgumentParser()
parser.add_argument("image", type=Path)
parser.add_argument("work", type=Path)
parser.add_argument("--expect-data-failure", action="store_true",
                    help="only for a disposable test image with a blocked /data mountpoint")
parser.add_argument("--player-ui", action="store_true", help="run player navigation tests with Pillow")
args = parser.parse_args()
work = args.work.resolve()
work.mkdir()
vm = work / "vm"
vm.mkdir()
(work / "k").symlink_to(home / "k")
(vm / "mknand.py").symlink_to(home / "vm/mknand.py")
for name in ("mk.sh", "boot.sh"):
    src = (home / "vm" / name).read_text()
    (vm / name).write_text(src.replace("/home/claude/vm", '"$PWD"'))
sp.run(["bash", "mk.sh", str(args.image.resolve()), "428", "72"], cwd=vm, check=True)
for name, size in (("sd.img", 256), ("shots.img", 200)):
    with (vm / name).open("xb") as f:
        f.truncate(size << 20)
sp.run(["mkfs.fat", "sd.img"], cwd=vm, check=True)
start = time.monotonic()
proc = sp.Popen(["env", "CPU=XBurstR2", "bash", "boot.sh", "64000K", "428,72"], cwd=vm)
sock = socket.socket(socket.AF_UNIX)
sock.settimeout(90)
try:
    for _ in range(200):
        try:
            sock.connect(str(vm/"a.sock"))
            break
        except (FileNotFoundError, ConnectionRefusedError):
            time.sleep(.02)
    else:
        raise RuntimeError("VM agent unavailable")
    stream = sock.makefile("rb")
    if stream.readline().strip() != b"READY":
        raise RuntimeError("missing agent handshake")

    def request(cmd):
        sock.sendall((cmd+"\n").encode())
        result = []
        while True:
            line = stream.readline()
            if not line:
                raise RuntimeError("VM agent closed")
            if line == b"OK\n":
                return b"".join(result).decode(errors="replace").strip()
            if line != b"READY\n":
                result.append(line)

    def run(cmd):
        return request("x "+cmd)

    if args.expect_data_failure:
        for _ in range(150):
            if "AP80 startup stopped at data" in (vm/"con.log").read_text(errors="replace"):
                break
            time.sleep(.2)
        else:
            raise RuntimeError("missing data mount failure")
        assert run("test -f /data && test ! -e /tmp/start.ok && echo blocked") == "blocked"
        assert not run("pidof ap80 apd apbt ap80-watch")
        print("Failed /data mount blocked startup, no player processes")
        sys.exit(0)

    # The media scanner also runs as apd (-m). Track only the persistent
    # playback daemon (-S), including during boot and watchdog recovery.
    daemons = """pidof ap80 && ps | awk '$3=="/usr/bin/apd" && $4=="-S" {print $1}'"""
    ready = daemons + " && test -s /tmp/fb.raw && echo active"
    for _ in range(100):
        ids = run(ready)
        if len(ids.split()) == 3 and ids.endswith("active") and ids.split()[0].isdigit():
            break
        time.sleep(.2)
    else:
        raise RuntimeError("player did not start")
    print("Time until UI, audio daemon and framebuffer:", round(time.monotonic()-start, 2))
    time.sleep(6)
    mounts = run("grep ' ubifs ' /proc/mounts")
    print(mounts)
    assert ' / ubifs ' in mounts and ' /data ubifs ' in mounts
    print(run("cat /proc/uptime; grep -E 'MemAvailable|MemFree|Cached:|SReclaimable' /proc/meminfo; "
              "cat /proc/sys/vm/dirty_background_bytes /proc/sys/vm/dirty_bytes; "
              "ps | grep -v '\\[' | head -30"))
    assert ids == run(ready)
    assert run("test -f /tmp/start.ok && echo started") == "started"
    print(run("cat /proc/mtd; cat /sys/class/mtd/mtd3/name"))
    assert " /mnt/sd_0 vfat " in run("grep sd_0 /proc/mounts")
    profile = run("cat /etc/ap80_profile")
    if profile in ("phase5", "phase6", "phase7", "phase8", "phase9", "phase10", "phase11", "phase12"):
        assert run("readlink /proc/1/exe") == "/bin/busybox"
        assert "BusyBox v1.37.0" in run("busybox | head -1")
        assert run("test ! -e /data/wallpaper.565 && echo clean") == "clean"
        assert run("ls -ln /bin/busybox").split()[2:4] == ["0", "0"]
        print("Verified static init, root ownership and no generated wallpaper")
    if profile in ("phase1", "phase1b", "phase2", "phase3", "phase4", "phase5", "phase6", "phase7", "phase8", "phase9", "phase10", "phase11", "phase12"):
        assert run("cat /proc/sys/vm/dirty_background_bytes /proc/sys/vm/dirty_bytes").split() == ["1048576", "3145728"]
    assert run("echo probe >/data/phase1-test && cat /data/phase1-test") == "probe"
    if args.player_ui:
        from player_ui import exercise
        exercise(request, run, vm, work)
        sys.exit(0)
    before = run("md5sum /tmp/fb.raw")
    request("d 180 430")
    time.sleep(.12)
    request("u")
    time.sleep(2)
    after = run("md5sum /tmp/fb.raw")
    print("Touch test:", before, after)
    assert before and after and before != after
    assert ids == run(ready)
    # One command per agent line. No periodic probes during the idle interval.
    sample = ("cat /proc/uptime; for p in $(pidof ap80 apd ap80-watch ap80.sh); do "
              "echo PID=$p; grep -E '^(Name|VmRSS|RssAnon|voluntary_ctxt_switches):' /proc/$p/status; "
              "grep -E '^(Pss|Private_Dirty):' /proc/$p/smaps_rollup; done")
    def snapshot(label):
        raw = run(sample)
        print(label, raw)
        uptime, *entries = raw.split("PID=")
        counts = {}
        for entry in entries:
            pid, *lines = entry.splitlines()
            fields = dict(line.split(":", 1) for line in lines)
            counts[pid] = int(fields["voluntary_ctxt_switches"])
        assert ids.split()[0] in counts and ids.split()[1] in counts
        return float(uptime.split()[0]), counts

    t0, start_counts = snapshot("Idle start")
    if profile in ("phase6", "phase7", "phase8", "phase9", "phase10", "phase11", "phase12"):
        stats=run("tail -1 /tmp/frame_stats.txt")
        print(stats)
        assert all(field in stats for field in ("grab_us=", "draw_us=", "queue_us=", "send_us=", "errors=0"))
    run("sleep 10")
    t1, end_counts = snapshot("Idle end")
    assert t1 - t0 >= 9.9 and start_counts.keys() == end_counts.keys()
    for pid, count in end_counts.items():
        print(f"PID {pid} voluntary switches/s: {(count-start_counts[pid])/(t1-t0):.2f}")
    assert ids == run(ready)
    if profile in ("phase1b", "phase2", "phase3", "phase4", "phase5", "phase6", "phase7", "phase8", "phase9", "phase10", "phase11", "phase12"):
        watcher = run("pidof ap80-watch")
        assert watcher.isdigit()
        ui, audio, _ = ids.split()
        run(f"kill -KILL {ui}")
        for _ in range(100):
            new = run(daemons).split()
            if len(new) == 2 and new[0] != ui and new[1] != audio:
                break
            time.sleep(.2)
        else:
            raise RuntimeError("UI and audio did not recover")
        assert run("grep '^exit 137$' /data/last_exit.log") == "exit 137"
        assert run("pidof ap80-watch") == watcher
        print("Recovered UI and audio:", new)
        # SIGTERM is the UI's graceful shutdown path. It must stay down.
        run(f"kill -TERM {new[0]}")
        for _ in range(60):
            if not run("pidof ap80-watch ap80"):
                break
            time.sleep(.2)
        else:
            raise RuntimeError("watcher did not honor clean shutdown")
        print("Clean exit verified")
    run("sync")
finally:
    sock.close()
    proc.terminate()
    proc.wait(10)
