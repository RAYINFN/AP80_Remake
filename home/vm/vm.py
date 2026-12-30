import socket,subprocess,time,os,re
V='/home/claude/vm/'
class VM:
    def __init__(s,mem='64000K',parts='428,72',cpu='XBurstR2'):
        os.system('pkill qemu-system; sleep .5'); s.p=subprocess.Popen(['bash',V+'boot.sh',mem,parts],env=dict(os.environ,CPU=cpu),stdout=open(V+'q.log','w'),stderr=subprocess.STDOUT)
        for i in range(100):
            time.sleep(.1)
            try: s.c=socket.socket(socket.AF_UNIX); s.c.connect(V+'a.sock'); break
            except OSError: pass
        s.f=s.c.makefile('rb'); s.t0=time.time(); s.k=0; s.c.settimeout(90)
        while True:
            l=s.f.readline()
            if b'READY' in l: break
    def r(s,c):
        s.c.sendall(c.encode()+b'\n'); o=[]
        while True:
            l=s.f.readline().decode('latin1')
            if l=='OK\n': return ''.join(o)
            if l.endswith('OK\n') and l[0]=='/': return ''.join(o)+l[:-3]
            if not l: raise EOFError
            o.append(l)
    def sh(s,c): return s.r('x '+c)
    def dn(s,x,y): s.r('d %d %d'%(x,y))
    def up(s): s.r('u')
    def tap(s,x,y,w=1): s.dn(x,y); time.sleep(.06); s.up(); time.sleep(w)
    def drag(s,a,b,n=10,hold=0,w=1):
        for i in range(n+1): s.dn(a[0]+(b[0]-a[0])*i/n,a[1]+(b[1]-a[1])*i/n); time.sleep(.02)
        time.sleep(hold); s.up(); time.sleep(w)
    def left(s): s.drag((300,300),(60,300))
    def right(s): s.drag((60,300),(300,300))
    def shot(s,n):
        import numpy as np; from PIL import Image
        os.makedirs('/tmp/wd',exist_ok=True); a=s.r('s %d'%s.k).split(); h,g=int(a[1]),int(a[2]); f=open(V+'shots.img','rb'); f.seek(s.k*1400832); b=f.read(1382400); s.k=(s.k+1)%140
        m=np.frombuffer(b[691200*h:691200*(h+1)],'u1').reshape(360,480,4)[::-1,:,2::-1]; Image.fromarray(m.transpose(1,0,2)).save('/tmp/wd/%s.png'%n); return g
    def mi(s): return {k:int(v) for k,v in re.findall(r'(\w+)(?:\(\w+\))?:\s+(\d+)',s.sh('cat /proc/meminfo'))}
    def mem(s,tag=''):
        m=s.mi(); p=s.sh('pidof hiby_player').split(); r=s.sh('cat /proc/%s/smaps_rollup /proc/%s/status'%(p[0],p[0])) if p else ''; g=lambda k:int((re.findall(k+r':\s+(\d+)',r) or [0])[0])
        print('%-26s total %d free %d avail %d cached %d shmem %d slab %d | player rss %d anon %d peak %d'%(tag,m['MemTotal'],m['MemFree'],m['MemAvailable'],m['Cached']+m['Buffers'],m['Shmem'],m['Slab'],g('Rss'),g('Anonymous'),g('VmHWM')),flush=True); return m
    def waitup(s,sec=120):
        t=time.time(); 
        while time.time()-t<sec:
            if 'F' in s.sh('tail -n 2 /tmp/flip.log 2>/dev/null'): break
            time.sleep(.5)
        print('first frames after %.0fs'%(time.time()-s.t0))
    def fl(s): return int(s.sh('grep -c F /tmp/flip.log') or 0)
    def quiet(s,mx=150):
        t=time.time()
        while time.time()-t<mx:
            a=s.fl(); time.sleep(2.5); b=s.fl()
            if b-a<4: return print('start-up finished after %.0fs'%(time.time()-s.t0))
        print('NOT quiet')
    def oom(s): return s.sh('dmesg | grep -iE "out of memory|oom|killed process" | tail -5')
# the whole system, started, with the card in
def start(**k):
    v=VM(**k); v.waitup(); v.quiet(); v.sh('mkdir -p /mnt/sd_0; mount -t vfat -o iocharset=utf8 /dev/mmcblk0 /mnt/sd_0'); v.r('e add'); time.sleep(8); return v
GG='/sys/class/android_usb/android0'
# a /sys with USB and a battery at 86 %, as the pictures want it
def fakesys(v):
    print(v.sh('mkdir -p /tmp/sysr; mount --move /sys /tmp/sysr 2>&1 || mount -t sysfs s /tmp/sysr; mount -t tmpfs none /sys 2>&1; cd /tmp/sysr; for i in *; do [ $i = class ] || ln -s /tmp/sysr/$i /sys/$i; done; mkdir -p /sys/class; for i in class/*; do ln -s /tmp/sysr/$i /sys/$i; done; G=%s; mkdir -p $G/f_mass_storage/lun $G/f_mass_storage/lun1; for f in functions enable idVendor idProduct bDeviceClass bDeviceSubClass bDeviceProtocol f_acm/instances MaxPower iManufacturer iProduct iSerial; do mkdir -p $(dirname $G/$f); echo > $G/$f; done; echo DISCONNECTED > $G/state; echo > $G/f_mass_storage/lun/file; echo > $G/f_mass_storage/lun1/file; echo mass_storage > $G/functions; ls /sys/class | wc -l; cat $G/state'%GG))
def battery(v): v.sh('P=/sys/class/power_supply/battery; rm -f /sys/class/power_supply; mkdir -p $P; echo Battery > $P/type; echo 86 > $P/capacity; echo Discharging > $P/status; echo 3980000 > $P/voltage_now; echo 1 > $P/present')
def first(v): v.tap(180,430,2); v.tap(180,212,2); v.tap(180,437,3); v.tap(180,430,3)      # the guide of the first start
def log(n=40):
    b=open(V+'con.log','rb').read(); return re.sub(r'(?:@A *~ *z)+','',''.join(chr(c) for c in b if c in(9,10) or 32<=c<127)).split('\n')[-n:]
