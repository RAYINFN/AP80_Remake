"""Read a trusted AP80 UBIFS with ubi-reader 0.8.16 as an unprivileged user."""
import os
from ubireader.ubifs import output
from ubireader.scripts.ubireader_extract_files import main

# The original profile uses 1001:1001 for the entire volume. Record the
# metadata here instead of asking the host to chown files to another user.
errors = []
def permissions(path, inode):
    info = inode["ino"]
    if (info.uid, info.gid) != (1001, 1001):
        errors.append(path)
    if not os.path.islink(path):
        os.chmod(path, info.mode)

output._set_file_perms = permissions
main()
if errors:
    raise SystemExit(f"unexpected owner: {errors[:3]}")
