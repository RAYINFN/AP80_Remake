"""Resolve executable dependencies with the firmware's loader under qemu-user."""
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1]).resolve()
loader = root / "lib/ld-2.16.so"
checked = 0
for directory in ("bin", "sbin", "usr/bin", "usr/sbin"):
    for program in (root / directory).iterdir():
        if program.is_symlink() or not program.is_file():
            continue
        with program.open("rb") as f:
            if f.read(4) != b"\x7fELF":
                continue
        if b"INTERP" not in subprocess.check_output(["readelf", "-l", program]):
            continue
        result = subprocess.run(
            ["qemu-mipsel", "-L", root, loader, "--library-path",
             f"{root}/lib:{root}/usr/lib", "--list", program],
            capture_output=True, timeout=10, text=True,
        )
        if result.returncode or "not found" in result.stdout + result.stderr:
            sys.exit(f"{program}: {result.stdout} {result.stderr}")
        checked += 1
if not checked:
    sys.exit("no dynamically linked executables tested")
print("Dynamic linker checks passed:", checked)
