"""Linux/QEMU smoke test. Run in an isolated environment with no running apd."""
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time
import wave

status = Path("/tmp/apd.st")
control = "/tmp/apd.sock"
pcm = Path("/tmp/bt_pcm")


def switches(pid):
    total = 0
    for file in Path(f"/proc/{pid}/task").glob("*/status"):
        for line in file.read_text().splitlines():
            if line.startswith("voluntary_ctxt_switches:"):
                total += int(line.split()[1])
    return total


def wait_for(check):
    end = time.monotonic() + 4
    while time.monotonic() < end:
        if check():
            return
        time.sleep(.02)
    raise TimeoutError(status.read_text() if status.exists() else "no status")


def state():
    return status.read_text().splitlines()


def read_exact(conn, size):
    data = bytearray()
    while len(data) < size:
        chunk = conn.recv(size - len(data))
        if not chunk:
            raise EOFError("truncated PCM")
        data.extend(chunk)
    return data


def test(player, client, server, playlist, use_alac=False):
    def send(command):
        client.sendto(command.encode(), control)

    def threads():
        return len(list(Path(f"/proc/{player.pid}/task").iterdir()))

    wait_for(lambda: status.exists() and Path(control).exists())
    send(f"list {playlist} 0 0 0")
    wait_for(lambda: state()[2].startswith("96000 "))
    if use_alac:
        assert state()[3] == "ALAC" and state()[2].split()[2] == "24"
    time.sleep(1)
    baseline = threads()
    before = switches(player.pid)
    time.sleep(5)
    print("threads including QEMU:", baseline, "voluntary switches:", switches(player.pid)-before)
    assert state()[2].split()[-1] == "0"
    # Switch rates with the decode ring already full. The larger refill
    # batch must never delay a new track or leave the decoder asleep.
    for index, rate in ((1,44100),(2,192000),(0,96000)):
        send(f"go {index} 0")
        wait_for(lambda: state()[2].startswith(f"{rate} "))
        assert threads()==baseline
    send("pause")
    wait_for(lambda: state()[1].startswith("2 "))
    send("resume")
    wait_for(lambda: state()[1].startswith("1 "))
    for _ in range(2):
        send("radio 89200")
        wait_for(lambda: state()[5].startswith("89200 ") and threads() == baseline+1)
        send("rseek 1")
        wait_for(lambda: state()[5].startswith("94300 "))
        send("radio off")
        wait_for(lambda: state()[1].split()[6] == "0" and threads() == baseline)
    send("out bt")
    send("go 0 0")
    conn, _ = server.accept()
    with conn:
        conn.settimeout(4)
        for _ in range(8):
            assert struct.unpack("<III", read_exact(conn, 12)) == (0x4d435042, 96000, 2048)
            read_exact(conn, 2048*8)
        send("quit")
    assert player.wait(4) == 0
    print("OK: playback, pause/resume, FM seek, thread cleanup, Bluetooth PCM")


if __name__ == "__main__":
    use_alac = sys.argv[1:2] == ["--alac"]
    if use_alac:
        del sys.argv[1]
    if any(os.path.lexists(p) for p in (status, control, pcm)):
        sys.exit("apd or Bluetooth socket/state already present")
    with tempfile.TemporaryDirectory() as tmp, socket.socket(socket.AF_UNIX) as server, \
            socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as client:
        tracks = []
        for rate in (96000,44100,192000):
            audio = Path(tmp)/f"silence-{rate}.wav"
            with wave.open(str(audio), "wb") as wav:
                wav.setparams((2, 2, rate, 0, "NONE", "NONE"))
                wav.writeframes(bytes(4*rate*16))
            if use_alac:
                encoded = audio.with_suffix(".m4a")
                subprocess.run(["ffmpeg", "-v", "error", "-i", audio, "-c:a", "alac",
                                "-sample_fmt", "s32p", encoded], check=True)
                audio = encoded
            tracks.append(str(audio))
        playlist = Path(tmp)/"list"
        playlist.write_text("\n".join(tracks)+"\n")
        server.bind(str(pcm))
        try:
            server.listen()
            server.settimeout(4)
            proc = subprocess.Popen([*sys.argv[1:], "-S"], env=dict(os.environ, APD_FAKE="1"))
            try:
                test(proc, client, server, playlist, use_alac)
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    proc.wait(5)
        finally:
            pcm.unlink(missing_ok=True)
