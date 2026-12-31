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
sock.settimeout(30)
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

    for _ in range(100):
        ids = run("pidof ap80 && pidof apd && test -s /tmp/fb.raw && echo active")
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
    assert ids == run("pidof ap80 && pidof apd && test -s /tmp/fb.raw && echo active")
    assert run("test -f /tmp/start.ok && echo started") == "started"
    print(run("cat /proc/mtd; cat /sys/class/mtd/mtd3/name"))
    assert " /mnt/sd_0 vfat " in run("grep sd_0 /proc/mounts")
    if run("cat /etc/ap80_profile") == "phase1":
        assert run("cat /proc/sys/vm/dirty_background_bytes /proc/sys/vm/dirty_bytes").split() == ["1048576", "3145728"]
    assert run("echo probe >/data/phase1-test && cat /data/phase1-test") == "probe"
    before = run("md5sum /tmp/fb.raw")
    request("d 180 430")
    time.sleep(.12)
    request("u")
    time.sleep(2)
    after = run("md5sum /tmp/fb.raw")
    print("Touch test:", before, after)
    assert before and after and before != after
    assert ids == run("pidof ap80 && pidof apd && test -s /tmp/fb.raw && echo active")
    run("sync")
finally:
    sock.close()
    proc.terminate()
    proc.wait(10)
