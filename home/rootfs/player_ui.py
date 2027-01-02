"""Exercise the 360x480 UI on the disposable Malta VM with a silent WAV."""
import io
import struct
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
        if tab == 0:  # first-run guide, shared system chrome
            assert im.getpixel((180, 25)) == (119, 119, 119)
            return im
        for i in range(4):
            pixels = im.crop((90*i, 430, 90*i+90, 480)).getdata()
            gold = sum(r > 170 and r > b+35 for r, g, b in pixels)
            assert (gold > 20) == (tab == i+1), (name, i, gold)
        return im

    welcome = shot("welcome", 0)
    assert not welcome.crop((0, 26, 360, 100)).getbbox()
    assert welcome.crop((141, 182, 219, 298)).getbbox()
    tap(180, 454)
    language = shot("language", 0)
    assert language.getpixel((180, 80)) == (85, 85, 85)
    tap(45, 454)
    assert shot("back-to-welcome", 0).crop((0, 26, 360, 480)) == welcome.crop((0, 26, 360, 480))
    tap(180, 454)
    tap(120, 107)
    english = shot("navigation-en", 0)
    tap(45, 454)
    selected = shot("language-en", 0)
    for im, active in ((language, 0), (selected, 1)):
        for i in range(2):
            pixels = im.crop((28, 27+i*54, 180, 80+i*54)).getdata()
            assert any(r > 170 and r > b+35 for r, g, b in pixels) == (active == i)
    tap(120, 53)
    guide = shot("navigation", 0)
    assert guide.crop((28, 26, 250, 80)) != english.crop((28, 26, 250, 80))
    for y in (80, 134, 188):
        assert guide.getpixel((180, y)) == (85, 85, 85)
    tap(180, 454)
    grid = shot("library")
    assert grid.getpixel((20, 100)) == (0, 0, 0)
    assert grid.getpixel((180, 100)) == (85, 85, 85)
    for y in (158, 234, 310, 386):
        assert grid.getpixel((24, y)) == (85, 85, 85)
    strip = (0, 387, 360, 428)
    assert not grid.crop(strip).getbbox()
    player_icon = (120, 440, 150, 468)
    assert grid.crop(player_icon).convert("L").getextrema()[1] == 98
    tap(135, 454)
    assert shot("disabled-tap").crop((0, 26, 360, 480)) == grid.crop((0, 26, 360, 480))
    tap(95, 270)
    playlists = shot("empty-playlists")
    assert playlists.crop((100, 26, 260, 80)).getbbox()  # New playlist
    assert not playlists.crop((12, 80, 348, 386)).getbbox()
    tap(45, 454)
    art_area = (76, 42, 284, 250)
    def check_note(im):
        pixels = list(im.crop(art_area).getdata())
        assert all(r == g == b for r, g, b in pixels)
        assert sum(r == 255 for r, g, b in pixels) > 200
        assert pixels.count((0, 0, 0)) > 39000
    buf = io.BytesIO()
    with wave.open(buf, "wb") as f:
        f.setparams((1, 2, 44100, 44100*45, "NONE", "NONE"))
        f.writeframesraw(b"")
    # Embed a deterministic two-colour PNG in a WAV ID3v2.3 APIC chunk.
    png = io.BytesIO()
    art = Image.new("RGB", (32, 32), (30, 160, 200))
    art.paste((240, 160, 48), (16, 0, 32, 32))
    art.save(png, format="PNG")
    pic = b"\0image/png\0\x03\0" + png.getvalue()
    frame = b"APIC" + len(pic).to_bytes(4, "big") + b"\0\0" + pic
    words = b"\0eng\0[00:00.00]AP80 embedded test"
    frame += b"USLT" + len(words).to_bytes(4, "big") + b"\0\0" + words
    size = bytes((len(frame) >> i) & 127 for i in (21, 14, 7, 0))
    tag = b"ID3\x03\0\0" + size + frame
    chunk = b"id3 " + len(tag).to_bytes(4, "little") + tag + bytes(len(tag) % 2)
    for name, extra in (("Test", chunk), ("ZTest", b"")):
        raw = bytearray(buf.getvalue())
        raw[4:8] = (int.from_bytes(raw[4:8], "little")+len(extra)).to_bytes(4, "little")
        header = "".join("\\%03o" % v for v in raw[:36]+extra+raw[36:])
        run("cd /mnt/sd_0 && { printf '" + header +
            "'; dd if=/dev/zero bs=88200 count=45 2>/dev/null; } > " + name + ".wav")
    # The VM exposes a disposable FAT volume. A second mount with identical
    # files must still run the scanner even if it can reuse all metadata.
    # Hold a finger on the empty list through a real index replacement.
    tap(95, 121)
    empty = shot("scan-empty")
    request("d 110 111")
    for insertion in range(2):
        # sdctl remounts the card automatically when the block device exists.
        # Cover extraction can still hold an SD file briefly after a refresh.
        for _ in range(10):
            if run("echo pending >/tmp/scan.st; umount /mnt/sd_0 && echo offline") == "offline":
                break
            time.sleep(.2)
        else:
            raise AssertionError(run("ls -l /proc/[0-9]*/fd/* /proc/[0-9]*/cwd | grep sd_0; ps"))
        for _ in range(50):
            status = run("cat /tmp/scan.st 2>/dev/null")
            if status.startswith("done "):
                break
            time.sleep(.2)
        print("Card mount", insertion+1, status, flush=True)
        assert status.startswith("done 2 "), status
        time.sleep(.5)
        if insertion == 0:
            held = shot("scan-held")
            assert held.crop((0, 26, 360, 385)) == empty.crop((0, 26, 360, 385))
            request("u")
            time.sleep(.7)
            indexed = shot("scan-indexed")
            assert indexed.crop((0, 26, 360, 385)) != empty.crop((0, 26, 360, 385))
            tap(45, 454)
            # Lose a release in the evdev stream. A partial frame must not
            # open the tapped item. The next independent tap must work.
            request("d 95 121")
            events = b"".join(struct.pack("<IIHHi", 0, 0, *v) for v in
                              ((0, 3, 0), (3, 53, 230), (1, 330, 0), (0, 0, 0)))
            raw = "".join("\\%03o" % v for v in events)
            run("printf '" + raw + "' >/tmp/ev0")
            time.sleep(.4)
            assert shot("scan-cancelled").crop((0, 26, 360, 385)) == grid.crop((0, 26, 360, 385))

    tap(245, 121)
    albums = shot("albums")
    assert not albums.crop(strip).getbbox()
    assert albums.crop((0, 26, 360, 385)) != grid.crop((0, 26, 360, 385))
    tap(45, 454)
    tap(95, 121)
    all_songs = shot("all")
    assert not all_songs.crop(strip).getbbox()
    assert all_songs.crop(player_icon) == grid.crop(player_icon)
    tap(135, 454)
    assert shot("all-disabled-tap").crop((0, 26, 350, 480)) == all_songs.crop((0, 26, 350, 480))
    tap(225, 454)
    tap(100, 55)
    tap(72, 398)
    tap(89, 260)
    shot("search")
    tap(102, 110)
    time.sleep(2)
    playing = shot("playing", 2)
    left = playing.getpixel((120, 146))
    right = playing.getpixel((240, 146))
    assert left[2] > left[0]+100 and right[0] > right[2]+100, (left, right)
    assert not playing.crop((290, 34, 360, 254)).getbbox()
    tap(36, 393)
    lyrics = shot("lyrics", 2)
    assert lyrics.crop(art_area) != playing.crop(art_area)
    assert not lyrics.crop((309, 34, 354, 70)).getbbox()
    text_area = (12, 35, 345, 251)
    first_line = (20, 52, 335, 92)
    assert lyrics.crop(first_line).getbbox()
    # Hold the output thread between selecting a track and publishing its
    # decoded segment. The UI must never see the old lyrics on the new path.
    def delayed_skip(cmd, name):
        run("apd -s 'card 0'")
        time.sleep(.4)
        run("apd -s " + cmd)
        time.sleep(.6)
        pending = run("cat /tmp/apd.st").splitlines()
        run("apd -s 'card 1'")
        time.sleep(1)
        result = shot(name, 2)
        assert int(pending[2].split()[4]) == 0, pending
        return result

    missing_words = delayed_skip("next", "lyrics-missing")
    assert not missing_words.crop(first_line).getbbox()
    assert missing_words.crop((100, 125, 260, 172)).getbbox()
    previous = delayed_skip("prev", "lyrics-embedded")
    assert previous.crop(text_area) == lyrics.crop(text_area)
    run("echo '[00:00.00]Sidecar' >/mnt/sd_0/ZTest.lrc")
    tap(252, 393)
    sidecar = shot("lyrics-sidecar", 2)
    assert sidecar.crop(first_line).getbbox()
    assert sidecar.crop(first_line) != lyrics.crop(first_line)
    tap(108, 393)
    assert shot("lyrics-back", 2).crop(text_area) == lyrics.crop(text_area)
    # Let the output thread cross the track boundary on its own.
    run("apd -s 'seek 43.5'")
    for _ in range(30):
        time.sleep(.2)
        if run("sed -n '5p' /tmp/apd.st").endswith("/ZTest.wav"):
            break
    else:
        raise AssertionError(run("cat /tmp/apd.st"))
    time.sleep(.5)
    assert shot("lyrics-auto", 2).crop(text_area) == sidecar.crop(text_area)
    tap(108, 393)
    tap(36, 393)
    assert shot("restored", 2).crop(art_area) == playing.crop(art_area)
    tap(252, 393)
    time.sleep(1)
    missing = shot("no-cover", 2)
    check_note(missing)
    tap(108, 393)
    time.sleep(1)
    assert shot("previous", 2).crop(art_area) == playing.crop(art_area)
    tap(225, 454)
    mini = shot("mini")
    library_area = (0, 26, 360, 387)
    assert mini.crop(library_area) == grid.crop(library_area)
    assert mini.crop((16, 388, 344, 415)).getbbox()
    assert mini.getpixel((320, 418))[0] > 0
    for name in ("paused", "resumed"):
        request("k 164 1")
        request("k 164 0")
        time.sleep(.8)
        if name == "paused":
            tap(180, 404)  # The empty strip must not open the player.
        state = shot(name)
        assert state.crop(library_area) == grid.crop(library_area)
        assert bool(state.crop(strip).getbbox()) == (name == "resumed")
        assert state.crop(player_icon).convert("L").getextrema()[1] == 255
        if name == "paused":
            tap(135, 454)
            assert shot("paused-player", 2).crop(art_area) == playing.crop(art_area)
            tap(225, 454)
    # While paused, keep the divider and the exact file-list viewport.
    tap(88, 342)
    files_playing = shot("files-playing")
    assert files_playing.crop(strip).getbbox()
    assert files_playing.getpixel((180, 386)) == (85, 85, 85)
    for name in ("files-paused", "files-resumed"):
        request("k 164 1")
        request("k 164 0")
        time.sleep(.8)
        current = shot(name)
        assert current.getpixel((180, 386)) == (85, 85, 85)
        assert current.crop(library_area) == files_playing.crop(library_area)
        assert bool(current.crop(strip).getbbox()) == (name == "files-resumed")
        if name == "files-paused":
            tap(180, 404)
            assert shot("files-paused-tap").crop((0, 26, 360, 428)) == current.crop((0, 26, 360, 428))
            tap(45, 454)
            tap(88, 342)
            assert not shot("files-enter-paused").crop(strip).getbbox()
    tap(45, 454)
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
    quick = shot("quick", 4)
    assert quick.getpixel((62, 180)) == (119, 119, 119)
    tap(30, 160)
    assert shot("dismissed").crop((0, 80, 360, 350)) == mini.crop((0, 80, 360, 350))
    tap(315, 454)
    # Start outside the small thumb but inside the original 48 px touch area.
    for y, xs in ((210, (190, 185, 176)), (270, (215, 225, 235))):
        for x in xs:
            request(f"d {x} {y+16}")
            time.sleep(.08)
        request("u")
        time.sleep(.35)
    adjusted = shot("adjusted", 4)
    assert adjusted.crop((150, 180, 340, 240)) != quick.crop((150, 180, 340, 240))
    assert adjusted.crop((150, 240, 340, 300)) != quick.crop((150, 240, 340, 300))
    for x, y in ((176, 210), (235, 270)):
        # White centre, dark corners, diameter 18 px.
        assert adjusted.getpixel((x, y)) == (255, 255, 255)
        assert adjusted.getpixel((x, y-9))[0] > 200
        assert adjusted.getpixel((x, y-10))[0] < 50
        assert adjusted.getpixel((x-8, y-8))[0] < 50
    tap(180, 330)
    bluetooth = shot("bluetooth", 4)
    assert bluetooth.crop((20, 80, 340, 420)) != adjusted.crop((20, 80, 340, 420))
    tap(45, 454)
    tap(315, 454)
    tap(180, 390)
    settings = shot("settings", 4)
    for i in range(1, 5):
        assert settings.getpixel((180, 26+54*i)) == (85, 85, 85)
    tap(140, 53)
    audio = shot("audio", 4)
    area = (0, 32, 350, 420)  # exclude the fading scrollbar
    assert audio.crop(area) != settings.crop(area)
    tap(40, 12)
    assert shot("audio-tap", 4).crop(area) == audio.crop(area)
    tap(180, 161)
    high = shot("gain-high", 4)
    assert high.crop((265, 138, 340, 184)) != audio.crop((265, 138, 340, 184))
    tap(180, 161)
    tap(45, 452)
    assert shot("returned", 4).crop(area) == settings.crop(area)
    tap(120, 161)
    display = shot("display", 4)
    assert not display.crop((28, 135, 332, 400)).getbbox()
    tap(45, 454)
    tap(120, 215)
    shot("power", 4)
    tap(120, 53)
    shot("shutdown-menu", None)
    tap(8, 220)
    tap(45, 454)
    tap(120, 269)
    system = shot("system", 4)
    # Seven standard rows now fit between the status and navigation bars.
    tap(140, 377)
    assert shot("about", 4).crop(area) != system.crop(area)
    tap(45, 454)
    tap(45, 454)
    tap(120, 269)
    tap(120, 215)
    storage = shot("storage", 4)
    assert any(r > 190 and r > b+35 for r,g,b in storage.crop((28, 65, 332, 130)).getdata())
    tap(225, 454)
    tap(88, 342)
    files = shot("files")
    assert files.getpixel((180, 80)) == (85, 85, 85)
    assert not files.crop((10, 290, 350, 370)).getbbox()
    tap(45, 452)
    before = shot("radio-disabled")
    tap(254, 342)
    after = shot("radio-tap")
    assert before.crop((184, 313, 348, 380)) == after.crop((184, 313, 348, 380))
    assert max(before.crop((184, 313, 348, 380)).convert("L").getdata()) < 130
    tap(45, 452)
    request("k 116 1")
    time.sleep(1.5)
    request("k 116 0")
    time.sleep(.5)
    shot("power-menu", None)
    tap(180, 329)
    assert shot("cancelled").crop((12, 82, 348, 380)) == before.crop((12, 82, 348, 380))
    print("Player navigation verified")
