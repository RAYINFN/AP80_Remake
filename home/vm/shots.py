# pictures for the read-me: the whole system in the 64 MB machine.  Starts from an empty /data (run mk.sh before)
from vm import *
import os
v=VM(); time.sleep(13); n=0
for i in range(int(os.environ.get('HI','40'))): v.shot('hi%02d'%i); time.sleep(.75)
v.sh('mkdir -p /mnt/sd_0; mount -t vfat -o iocharset=utf8 /dev/mmcblk0 /mnt/sd_0')
v.tap(180,430,2); v.shot('lang'); v.tap(180,212,2); v.shot('theme'); v.tap(90,240,1.5); v.shot('theme_w'); v.tap(270,240,1.5); v.tap(180,437,3); v.shot('done'); v.tap(180,430,3)
fakesys(v); battery(v); 
for i in range(5): time.sleep(7); v.left(); v.right()
v.shot('home'); v.r('e add'); time.sleep(6); v.left(); v.right(); time.sleep(6)
v.tap(90,140,5); v.shot('songs'); v.tap(180,275,6); v.shot('list2'); v.tap(120,440,4); v.shot('play'); v.tap(140,450,2); v.shot('words'); v.tap(60,450,2); v.shot('w2'); v.tap(60,450,1.5); v.tap(140,450,1.5); v.shot('w3'); v.tap(140,450,1.5); v.drag((180,60),(180,420)); time.sleep(1); v.tap(40,67,2)
v.tap(270,330,2.5); v.shot('settings'); v.tap(180,223,2.5); v.shot('sound'); v.tap(40,67,2); v.tap(180,277,2.5); v.shot('display'); v.tap(40,67,2); v.tap(40,67,2.5)
v.drag((180,3),(180,300)); time.sleep(1.2); v.shot('centre'); v.tap(180,430,2)
v.left(); time.sleep(1); v.shot('home2'); v.tap(90,140,3); v.shot('files'); v.tap(180,157,3); v.shot('files2'); v.tap(40,67,2); v.tap(40,67,2); v.tap(270,140,5); v.shot('tasks'); v.tap(40,67,2); v.right(); time.sleep(1); v.tap(90,340,4); v.shot('book'); v.tap(40,67,2)
v.tap(270,330,2.5); v.tap(180,277,2.5); v.tap(100,250,1.5); v.shot('display_w'); v.tap(40,67,2); v.shot('settings_w'); v.tap(40,67,2.5); v.tap(90,140,3); v.shot('songs_w'); v.tap(40,67,2)
v.p.terminate()
