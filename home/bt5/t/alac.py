"""Run with the rootfs build directory as argument. Requires host FFmpeg."""
from pathlib import Path
import struct
import subprocess as sp
import sys
import tempfile

here = Path(__file__).resolve().parent
bt = Path(sys.argv[1]).resolve() / "bt5"
ff = bt / "ff"
apd = bt / "apd"


def check(probe, path, rate, bits, channels):
    # Different signed ramps for left and right, with 24-bit low bits in use.
    raw, stereo = bytearray(), bytearray()
    for i in range(16384 + 317):
        values = []
        for c in range(channels):
            v = (i * (513 + 8*c) + c*717) % (1 << bits) - (1 << (bits-1))
            raw.extend(v.to_bytes(bits//8, "little", signed=True))
            values.append(v << (24-bits))
        stereo.extend(struct.pack("<ii", values[0], values[-1]))
    fmt = "s16p" if bits == 16 else "s32p"
    sp.run(["ffmpeg", "-v", "error", "-f", f"s{bits}le", "-ar", str(rate),
            "-ac", str(channels), "-i", "-", "-c:a", "alac", "-sample_fmt", fmt,
            "-f", "caf" if path.suffix == ".caf" else "ipod", path],
           input=raw, check=True)
    data = sp.check_output(["qemu-mipsel", probe, path, str(rate), str(bits), str(channels)])
    assert data[:len(stereo)] == stereo, (path.name, "PCM")
    expected = b"".join(stereo[f*8:(f+997)*8] for f in (4379, 0))
    assert data[len(stereo):] == expected, (path.name, "seek")
    print("OK", path.name, rate, bits, channels, "metadata, PCM and seek", flush=True)


with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    probe = work / "probe"
    sp.run(["mmcc", "-static", "-O2", "-D_GNU_SOURCE", "-I", ff/"include",
            here/"alac.c", apd/"dec.o", apd/"md5.o", "-L", ff/"lib",
            "-lavformat", "-lavcodec", "-lswresample", "-lavutil", "-lm",
            "-lpthread", "-o", probe], check=True)
    for name, rate, bits, channels in (
            ("mono.M4A", 44100, 16, 1), ("stereo.m4a", 44100, 16, 2),
            ("hires.m4a", 192000, 24, 2), ("test.alac", 96000, 24, 2),
            ("test.caf", 48000, 24, 2), ("test.m4b", 48000, 24, 1),
            ("test.mp4", 88200, 16, 2)):
        check(probe, work/name, rate, bits, channels)
    aac = work / "aac.m4a"
    sp.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "anullsrc=r=44100:cl=stereo",
            "-t", "0.5", "-c:a", "aac", aac], check=True)
    sp.run(["qemu-mipsel", probe, aac, "44100", "0", "2"], check=True)
    print("OK AAC in M4A")
