"""Summarize AP80 fps_result.txt, including optional Phase 6 timing samples."""
import re
import statistics
import sys
from pathlib import Path

rows = []
timing = []
for line in Path(sys.argv[1]).read_text(errors="replace").splitlines():
    sample = re.match(r"TE_Hz ([0-9.]+)\s+LCD_fps ([0-9.]+)(?: end_ms (\d+))?", line)
    if sample:
        rows.append((float(sample[1]), float(sample[2]), int(sample[3] or 0)))
    if line.startswith("UI "):
        timing.append({k:int(v) for k,v in re.findall(r"(\w+)=(\d+)", line)})
if not rows:
    sys.exit("No LCD samples")
hz, fps, end = zip(*rows)
print(f"{len(rows)} windows, TE {statistics.mean(hz):.2f} Hz, LCD {statistics.mean(fps):.2f} FPS, "
      f"range {min(fps):.1f}–{max(fps):.1f}, median {statistics.median(fps):.2f}")
# Retain complete UI windows only. The first interrupt snapshot precedes
# the first printed LCD sample by approximately three seconds.
if end[0]:
    timing = [s for s in timing if end[0]-3000 <= s["t_ms"]-s["span_ms"] and s["t_ms"] <= end[-1]]
if timing:
    frames = sum(s["frames"] for s in timing)
    print(f"{len(timing)} complete UI windows, {frames} submissions attempted")
    for key in ("prep_us","grab_us","draw_us","queue_us","send_us"):
        print(f"{key} {sum(s[key]*s['frames'] for s in timing)/frames:.0f}")
    for key in ("quick","waits","edges","errors","over"):
        print(key, sum(s[key] for s in timing))
    print("peak_us", max(s["peak_us"] for s in timing))
