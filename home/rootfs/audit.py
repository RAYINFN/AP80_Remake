"""Check the generated filesystem before packaging."""
from pathlib import Path
import re
import subprocess
import sys

target = Path(sys.argv[1])
for path in target.rglob("*"):
    if path.is_symlink() and path != target / "etc/mtab":
        if not path.resolve().is_relative_to(target.resolve()) or not path.exists():
            sys.exit(f"Broken or external link: {path}")
for name in ("sbin/init", "bin/sh", "sbin/mdev", "sbin/sysctl", "usr/sbin/ubimkvol"):
    if not (target / name).samefile(target / "bin/busybox"):
        sys.exit(f"Missing BusyBox applet: {name}")
for name in ("bin/busybox", "usr/bin/ap80", "usr/bin/ap80-watch", "usr/bin/apd", "usr/bin/apbt"):
    if b"INTERP" in subprocess.check_output(["readelf", "-l", target / name]):
        sys.exit(f"Expected static executable: {name}")
# Resolve each ELF dependency in the device tree, not the build host.
count = 0
for path in target.rglob("*"):
    if path.is_symlink() or not path.is_file():
        continue
    with path.open("rb") as f:
        magic = f.read(4)
    if magic.startswith(b"#!"):
        with path.open("rb") as script:
            interpreter = script.readline()[2:].split()[0].decode()
        if not (target / interpreter.lstrip("/")).is_file():
            sys.exit(f"{path}: missing interpreter {interpreter}")
    if magic != b"\x7fELF":
        continue
    count += 1
    info = subprocess.check_output(["readelf", "-Wd", "-l", path], text=True)
    for lib in re.findall(r"\(NEEDED\).*?\[(.*?)\]", info):
        if not any((target / prefix / lib).is_file() for prefix in ("lib", "usr/lib")):
            sys.exit(f"{path}: missing {lib}")
    for loader in re.findall(r"Requesting program interpreter: (.*?)\]", info):
        if not (target / loader.lstrip("/")).is_file():
            sys.exit(f"{path}: missing {loader}")
print("ELF files audited:", count)
