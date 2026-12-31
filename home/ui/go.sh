# builds the interface and puts it into the system (fw/new).  UX=-DPROF bash go.sh: with timing
cd /home/claude/ui && bash mk.sh && install -o 1001 -g 1001 -m 755 ap80 wallpaper.sh ../fw/new/usr/bin/
