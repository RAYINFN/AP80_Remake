#!/bin/sh
# Runs only if fps_test.txt exists in the root of the SD card.
# Counts panel TE pulses (real refresh rate) and LCD DMA frames for 60 s.
SD=/mnt/sd_0
[ -f $SD/fps_test.txt ] || exit 0
R=/tmp/fps_result.txt
snap() { awk -v u="$(cut -d' ' -f1 /proc/uptime)" '/slcd_vsync/{t=$2} /lcdc/{d=$2} END{print u, t+0, d+0}' /proc/interrupts; }
sleep 20
echo "TE_Hz = panel refresh rate, LCD_fps = frames sent to panel (keep swiping the home screen)" >$R
A=$(snap)
i=0
while [ $i -lt 20 ]; do
    sleep 3
    B=$(snap)
    echo "$A $B" | awk '{s=$4-$1; if(s>0) printf "TE_Hz %.1f  LCD_fps %.1f end_ms %.0f\n", ($5-$2)/s, ($6-$3)/s, $4*1000}' >>$R
    A=$B
    i=$((i+1))
done
grep -E 'slcd_vsync|lcdc' /proc/interrupts >>$R
[ ! -s /tmp/frame_stats.txt ] || cat /tmp/frame_stats.txt >>$R
cp $R $SD/fps_result.txt && sync
