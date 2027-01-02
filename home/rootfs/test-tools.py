"""Exercise target utilities against scratch data only. No host mounts or device I/O."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(sys.argv[1]).resolve() / "back"
if (root / "etc/ap80_profile").read_text().strip() not in ("phase5", "phase6", "phase7", "phase8", "phase9", "phase10", "phase11", "phase12"):
    sys.exit("expected independent rootfs")

with tempfile.TemporaryDirectory() as work:
    def run(program, *args):
        return subprocess.check_output(["qemu-mipsel", "-L", root, root / program, *args],
                                       cwd=work, timeout=20)

    def bb(*args):
        return run("bin/busybox", *args)

    for file in root.rglob("*"):
        if file.is_symlink() or not file.is_file():
            continue
        with file.open("rb") as f:
            if f.read(9) == b"#!/bin/sh":
                bb("sh", "-n", file)
    bb("sleep", ".01")
    tmp = Path(work)
    (tmp / "data/files").mkdir(parents=True)
    (tmp / "data/files/omitted").write_text("excluded")
    (tmp / "data/preferences").write_text("retained")
    bb("tar", "-cf", "data.tar", "-C", work, "--exclude", "data/files", "data")
    (tmp / "restored").mkdir()
    bb("tar", "-xf", "data.tar", "-C", "restored")
    if (tmp / "restored/data/files").exists() or (tmp / "restored/data/preferences").read_text() != "retained":
        sys.exit("backup restore mismatch")
    run("usr/bin/wallconv", "-c", Path(__file__).resolve().with_name("cover-test.png"), "cover.raw", "208")
    if (tmp / "cover.raw").stat().st_size != 208*208*4:
        sys.exit("cover conversion failed")
    print("OK: shell syntax, fractional sleep, selective backup and cover conversion")
