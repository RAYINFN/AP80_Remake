# ui.py: runs ap80 in the emulator and plays a script. Lines: "wait S", "tap X Y", "long X Y", "swipe X0 Y0 X1 Y1 MS", "key CODE [HOLDMS]", "shot NAME", "sh CMD"
import os,sys,time,struct,subprocess,threading
B='/tmp/s4/tmp'; os.makedirs(B,exist_ok=True)
from PIL import Image
def main(script,secs=90,keep=False,out='/tmp/shots'):
    os.makedirs(out,exist_ok=True)
    for f in ('ev0','ev1','fb.raw','flip.log','apd.st','apd.sock','ui.log'):
        try: os.unlink(B+'/'+f)
        except OSError: pass
    os.mkfifo(B+'/ev0'); os.mkfifo(B+'/ev1')
    p=subprocess.Popen(['bash','/home/claude/sim4/run.sh',str(secs),'/bin/sh','-c','cd /tmp; /usr/bin/ap80 >/tmp/ui.log 2>&1; echo EXIT $? >>/tmp/ui.log'],stdout=subprocess.DEVNULL,stderr=subprocess.STDOUT)
    e0=os.open(B+'/ev0',os.O_RDWR); e1=os.open(B+'/ev1',os.O_RDWR)
    def ev(fd,*l):
        t=time.clock_gettime(time.CLOCK_MONOTONIC); os.write(fd,b''.join(struct.pack('<iiHHi',int(t),int(t%1*1e6),a,b,c) for a,b,c in l))
    def pt(x,y): px,py=conv(x,y); ev(e0,(3,0x39,0),(3,0x35,px),(3,0x36,py),(0,2,0),(1,0x14a,1),(0,0,0))
    def up(): ev(e0,(0,2,0),(1,0x14a,0),(0,0,0))
    def conv(x,y): return CONV(x,y)
    def shot(n):
        b=open(B+'/fb.raw','rb').read(); fl=open(B+'/flip.log').read().count('F'); im=Image.frombuffer('RGB',(480,360),b[(fl&1)*691200:][:691200],'raw','BGRX',0,1)
        im.transpose(Image.ROTATE_270).save(f'{out}/{n}.png')
    for l in script.strip().splitlines():
        w=l.split(); c=w[0]
        if c=='wait': time.sleep(float(w[1]))
        elif c=='tap': pt(int(w[1]),int(w[2])); time.sleep(.07); up(); time.sleep(.05)
        elif c=='long': pt(int(w[1]),int(w[2])); time.sleep(.9); up()
        elif c=='swipe':
            a=list(map(int,w[1:6])); n=max(a[4]//12,2)
            for i in range(n+1): pt(a[0]+(a[2]-a[0])*i//n,a[1]+(a[3]-a[1])*i//n); time.sleep(.012)
            up()
        elif c=='hold':
            a=list(map(int,w[1:7])); n=max(a[4]//12,2)
            for i in range(n+1): pt(a[0]+(a[2]-a[0])*i//n,a[1]+(a[3]-a[1])*i//n); time.sleep(.012)
            time.sleep(a[5]/1000)
            if len(w)>7: shot(w[7])
            up()
        elif c=='key': ev(e1,(1,int(w[1]),1),(0,0,0)); time.sleep(float(w[2])/1000 if len(w)>2 else .06); ev(e1,(1,int(w[1]),0),(0,0,0))
        elif c=='knob': ev(e1,(1,int(w[1]),1),(0,0,0))
        elif c=='shot': shot(w[1])
        elif c=='sh': print(subprocess.run(l[3:],shell=True,capture_output=True,text=True).stdout)
        if p.poll() is not None: print('ended at',l); break
    p.terminate(); subprocess.run(['pkill','-P',str(p.pid)]); p.wait(); print(open(B+'/ui.log').read()[-1500:])
CONV=lambda x,y:(x,y)
if __name__=='__main__': main(open(sys.argv[1]).read() if len(sys.argv)>1 else sys.stdin.read(),int(sys.argv[2]) if len(sys.argv)>2 else 90)
