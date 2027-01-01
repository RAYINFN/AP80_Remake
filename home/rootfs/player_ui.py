"""Exercise the 360x480 UI on the disposable Malta VM with a silent WAV."""
import io
import time
import wave

from PIL import Image


def exercise(request, run, vm, work):
    processes = run("pidof ap80 && pidof apd").split()
    assert len(processes) == 2

    def tap(x, y):
        request(f"d {x} {y}")
        time.sleep(.1)
        request("u")
        time.sleep(.9)

    def shot(name, tab=3):
        assert run("pidof ap80 && pidof apd").split() == processes
        slot = int(request("s 0").split()[1])
        size = 480 * 360 * 4
        with (vm / "shots.img").open("rb") as f:
            f.seek(slot * size)
            raw = Image.frombytes("RGB", (480, 360), f.read(size), "raw", "BGRX")
        im = raw.transpose(Image.Transpose.ROTATE_270)
        im.save(work / (name + ".png"))
        print("Captured", name, flush=True)
        assert im.getpixel((180, 428)) == (119, 119, 119)
        for i in range(4):
            pixels = im.crop((90*i, 430, 90*i+90, 480)).getdata()
            gold = sum(r > 170 and r > b+35 for r, g, b in pixels)
            assert (gold > 20) == (tab == i+1), (name, i, gold)
        return im

    tap(180, 430)
    tap(120, 210)
    tap(180, 430)
    shot("library")
    buf = io.BytesIO()
    with wave.open(buf, "wb") as f:
        f.setparams((1, 2, 44100, 44100*45, "NONE", "NONE"))
        f.writeframesraw(b"")
    header = "".join("\\%03o" % v for v in buf.getvalue())
    run("cd /mnt/sd_0 && { printf '" + header +
        "'; dd if=/dev/zero bs=88200 count=45 2>/dev/null; } > Test.wav")
    tap(115, 102)
    tap(303, 68)
    tap(250, 125)
    time.sleep(3)
    shot("all")
    tap(225, 454)
    tap(100, 55)
    tap(72, 398)
    tap(89, 260)
    shot("search")
    tap(102, 110)
    time.sleep(2)
    shot("playing", 2)
    tap(225, 454)
    shot("mini")
    tap(315, 454)
    settings = shot("settings", 4)
    tap(140, 116)
    audio = shot("audio", 4)
    area = (0, 32, 350, 420)  # exclude the fading scrollbar
    assert audio.crop(area) != settings.crop(area)
    tap(40, 64)
    assert shot("audio-tap", 4).crop(area) == audio.crop(area)
    tap(45, 452)
    assert shot("returned", 4).crop(area) == settings.crop(area)
    tap(225, 454)
    tap(140, 304)
    shot("files")
    tap(45, 452)
    tap(140, 342)
    shot("radio")
    tap(45, 452)
    print("Player navigation verified")
