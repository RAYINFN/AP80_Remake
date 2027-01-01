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
        if tab is None:  # modal backdrop dims the footer
            assert im.getpixel((180, 454))[0] < 119
            return im
        assert im.getpixel((180, 428)) == (119, 119, 119)
        for i in range(4):
            pixels = im.crop((90*i, 430, 90*i+90, 480)).getdata()
            gold = sum(r > 170 and r > b+35 for r, g, b in pixels)
            assert (gold > 20) == (tab == i+1), (name, i, gold)
        return im

    tap(180, 430)
    tap(120, 210)
    tap(180, 430)
    grid = shot("library")
    assert grid.getpixel((20, 100)) == (0, 0, 0)
    assert grid.getpixel((180, 100)) == (85, 85, 85)
    for y in (168, 254, 340):
        assert grid.getpixel((24, y)) == (85, 85, 85)
    buf = io.BytesIO()
    with wave.open(buf, "wb") as f:
        f.setparams((1, 2, 44100, 44100*45, "NONE", "NONE"))
        f.writeframesraw(b"")
    header = "".join("\\%03o" % v for v in buf.getvalue())
    run("cd /mnt/sd_0 && { printf '" + header +
        "'; dd if=/dev/zero bs=88200 count=45 2>/dev/null; } > Test.wav")
    # The VM exposes a disposable FAT volume. A second mount with identical
    # files must still run the scanner even if it can reuse all metadata.
    for insertion in range(2):
        # sdctl remounts the card automatically when the block device exists.
        assert run("echo pending >/tmp/scan.st; umount /mnt/sd_0 && echo offline") == "offline"
        for _ in range(50):
            status = run("cat /tmp/scan.st 2>/dev/null")
            if status.startswith("done "):
                break
            time.sleep(.2)
        print("Card mount", insertion+1, status, flush=True)
        assert status.startswith("done 1 "), status
        time.sleep(.5)

    tap(245, 121)
    shot("albums")
    tap(45, 454)
    tap(95, 121)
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
    mini = shot("mini")
    request("k 115 1")
    request("k 115 0")
    time.sleep(.15)
    # A horizontal swipe on the overlay must not change volume or open search.
    for x in (36, 140, 260):
        request(f"d {x} 56")
        time.sleep(.05)
    request("u")
    time.sleep(.15)
    volume = shot("volume")
    assert volume.getpixel((30, 56))[0] > 180
    assert volume.getpixel((270, 56))[0] < 100
    assert not volume.crop((0, 26, 360, 34)).getbbox()
    assert volume.getpixel((120, 56))[0] < 100
    time.sleep(2)
    assert shot("volume-hidden").crop((0, 26, 360, 70)) == mini.crop((0, 26, 360, 70))
    tap(315, 454)
    settings = shot("settings", 4)
    for i in range(1, 7):
        assert settings.getpixel((180, 38+53*i)) == (85, 85, 85)
    tap(140, 116)
    audio = shot("audio", 4)
    area = (0, 32, 350, 420)  # exclude the fading scrollbar
    assert audio.crop(area) != settings.crop(area)
    tap(40, 64)
    assert shot("audio-tap", 4).crop(area) == audio.crop(area)
    tap(180, 298)
    high = shot("gain-high", 4)
    assert high.crop((265, 276, 340, 322)) != audio.crop((265, 276, 340, 322))
    tap(180, 298)
    tap(45, 452)
    assert shot("returned", 4).crop(area) == settings.crop(area)
    tap(225, 454)
    tap(315, 454)
    tap(120, 274)
    shot("power", 4)
    tap(120, 134)
    shot("shutdown-menu", None)
    tap(8, 220)
    tap(45, 454)
    tap(120, 330)
    shot("system", 4)
    tap(120, 292)
    storage = shot("storage", 4)
    assert any(r > 190 and r > b+35 for r,g,b in storage.crop((28, 110, 332, 300)).getdata())
    tap(225, 454)
    tap(88, 342)
    files = shot("files")
    assert not files.crop((10, 290, 350, 370)).getbbox()
    tap(45, 452)
    before = shot("radio-disabled")
    tap(254, 342)
    after = shot("radio-tap")
    assert before.crop((184, 313, 348, 380)) == after.crop((184, 313, 348, 380))
    assert max(before.crop((184, 313, 348, 380)).convert("L").getdata()) < 130
    tap(45, 452)
    print("Player navigation verified")
