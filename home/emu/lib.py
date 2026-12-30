# what a script can do with the emulated player; a script begins with  exec(open('/home/claude/emu/lib.py').read())
import os,sys,time,struct,socket,subprocess
import numpy as np
from PIL import Image
S='/simt'; T=S+'/tmp/'; f=os.open(sys.argv[1],os.O_RDWR); g=os.open(S+'/dev/input/event1',os.O_RDWR); os.makedirs('/tmp/wd',exist_ok=True)
def ev(*e): os.write(f,b''.join(struct.pack('<IIHHi',0,0,*x) for x in e))
def dn(x,y): ev((3,53,int(x)),(3,54,int(y)),(0,2,0),(0,0,0))          # finger at x, y (360 x 480)
def up(): ev((1,330,0),(0,2,0),(0,0,0))
def tap(x,y,w=.5): dn(x,y); time.sleep(.06); dn(x,y); time.sleep(.03); up(); time.sleep(w)
def path(pts,dt=.02,n=12,w=.5):                                       # along these points, then let go
    for (a,b),(c,d) in zip(pts,pts[1:]):
        for i in range(n+1): dn(a+(c-a)*i/n,b+(d-b)*i/n); time.sleep(dt)
    if w>=0: up(); time.sleep(w)
def swipe(x0,x1,y=300): path([(x0,y),(x1,y)],dt=.012,n=8)
def drag(d):                                                          # moves a list by d pixels, without throwing it
    y=400 if d>0 else 120; dn(180,y); time.sleep(.03)
    for k in range(20): y-=d/20; dn(180,int(y)); time.sleep(.02)
    time.sleep(.3); up(); time.sleep(.5)
def key(c,t=.08):                                                     # 116 power/wheel, 114 115 volume, 163 164 165 next play previous
    for v in(1,0): os.write(g,struct.pack('<IIHHi',0,0,1,c,v)+struct.pack('<IIHHi',0,0,0,0,0)); time.sleep(t)
def flips(): return open(T+'flip.log').read().count('F')
def pic():
    k=''.join(l[0] for l in open(T+'flip.log') if l.endswith('\n')); y=k[:k.rfind('F')].count('G')%2; b=open(T+'fb.raw','rb').read(); B=len(b)//2; return Image.fromarray(np.frombuffer(b[B*y:B*y+B],'u1').reshape(360,480,4)[::-1,:,2::-1].transpose(1,0,2).copy())
def shot(n): pic().save('/tmp/wd/%s.png'%n)
def cmd(s): open(T+'dbg','w').write(s+'\n')                           # only with UX=-DDBG, see ui/dbg.c: "scan", "X 0 all" plays everything, "S" tells the state
def uevent(*l): s=socket.socket(socket.AF_NETLINK,socket.SOCK_DGRAM,15); s.bind((0,0)); s.sendto('\0'.join(l).encode()+b'\0',(0,1))
def card(on):                                                         # card in / out
    a='add' if on else 'remove'; p='/devices/platform/jzmmc_v1.2.0/mmc_host/mmc0/mmc0:0001/block/mmcblk0'
    if on: subprocess.run('mountpoint -q %s/mnt/sd_0 || { mount -t tmpfs none %s/mnt/sd_0; cp -r /home/claude/emu/music/. %s/mnt/sd_0/; }'%(S,S,S),shell=True)
    else: subprocess.run(['umount','-l',S+'/mnt/sd_0'])
    for t,d,n in(('partition',p+'/mmcblk0p1','mmcblk0p1'),('disk',p,'mmcblk0')): uevent('%s@%s'%(a,d),'ACTION='+a,'DEVPATH='+d,'SUBSYSTEM=block','MAJOR=179','MINOR=0','DEVNAME='+n,'DEVTYPE='+t,'SEQNUM=900'); time.sleep(.02)
def plug(on):                                                         # USB cable
    G=S+'/sys/class/android_usb/android0/'; p='/devices/virtual/android_usb/android0'; open(G+'state','w').write('CONFIGURED\n' if on else 'DISCONNECTED\n')
    for s in (['CONNECTED','CONFIGURED'] if on else ['DISCONNECTED']): uevent('change@'+p,'ACTION=change','DEVPATH='+p,'SUBSYSTEM=android_usb','USB_STATE='+s,'SEQNUM=950'); time.sleep(.1)
def first(): tap(180,430,1); tap(180,212,1); tap(180,437,1.3); tap(180,430,1.8)      # through the guide of the first start, simplified Chinese
def crashed(): return open('/tmp/p.log','rb').read().count(b'SIG ')
for _ in range(300):
    try:
        if flips()>=29: break
    except OSError: pass
    time.sleep(.2)
time.sleep(4)
