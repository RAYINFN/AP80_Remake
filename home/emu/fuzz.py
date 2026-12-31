import sys,random,os,time,struct,subprocess
sys.path.insert(0,'/home/claude/emu')
seed=int(sys.argv[1]); secs=int(sys.argv[2]); random.seed(seed)
B='/tmp/s4/tmp'
for f in ('ev0','ev1','fb.raw','flip.log','apd.st','apd.sock','ui.log'):
    try: os.unlink(B+'/'+f)
    except OSError: pass
os.mkfifo(B+'/ev0'); os.mkfifo(B+'/ev1')
p=subprocess.Popen(['bash','/home/claude/emu/run.sh',str(secs+15),'/bin/sh','-c','cd /tmp; /usr/bin/ap80 >/tmp/ui.log 2>&1; echo EXIT $? >>/tmp/ui.log'],stdout=subprocess.DEVNULL,stderr=subprocess.STDOUT)
e0=os.open(B+'/ev0',os.O_RDWR|os.O_NONBLOCK); e1=os.open(B+'/ev1',os.O_RDWR|os.O_NONBLOCK)
def ev(fd,*l):
    t=time.time()
    try: os.write(fd,b''.join(struct.pack('<iiHHi',int(t),int(t%1*1e6),a,b,c) for a,b,c in l))
    except BlockingIOError: pass
pt=lambda x,y: ev(e0,(3,53,x),(3,54,y),(0,2,0),(0,0,0)); up=lambda: ev(e0,(0,2,0),(1,330,0),(0,0,0))
time.sleep(4); t0=time.time(); n=0; log=[]
while time.time()-t0<secs and p.poll() is None:
    r=random.random(); n+=1
    if random.random()<.35:
        k=random.randrange(5); y0=random.randrange(60,440); a=[[180,475,random.randrange(100,260),random.choice([440,380,300,200])],[4,y0,random.choice([30,120]),y0+9],[356,y0,random.choice([330,240]),y0+9],[180,476,180,300],[random.randrange(80,280),240,random.randrange(80,280),random.choice([240,60])]][k]
        hold=random.choice([0,0,.2,.65]); log.append(('g',k,*a,hold)); q=random.choice([5,12])
        for i in range(q+1): pt(a[0]+(a[2]-a[0])*i//q,a[1]+(a[3]-a[1])*i//q); time.sleep(.012)
        time.sleep(hold); up(); time.sleep(random.choice([.03,.3,.8]))
    elif r<.62: x,y=random.randrange(360),random.randrange(480); log.append(('tap',x,y)); pt(x,y); time.sleep(.05); up(); time.sleep(random.choice([.05,.2,.6]))
    elif r<.7: x,y=random.randrange(360),random.randrange(480); log.append(('long',x,y)); pt(x,y); time.sleep(.8); up(); time.sleep(.3)
    elif r<.92:
        a=[random.randrange(360),random.randrange(480),random.randrange(360),random.randrange(480)]
        if random.random()<.2: a=[180,3,180,400]
        log.append(('sw',*a)); k=random.choice([4,10,20])
        for i in range(k+1): pt(a[0]+(a[2]-a[0])*i//k,a[1]+(a[3]-a[1])*i//k); time.sleep(.012)
        up(); time.sleep(random.choice([.05,.4]))
    else:
        c=random.choice([106,105,164,163,165,116,106,105]); log.append(('key',c)); ev(e1,(1,c,1),(0,0,0)); time.sleep(random.choice([.05,.05,.6])); ev(e1,(1,c,0),(0,0,0)); time.sleep(.2)
    if n%40==0: ev(e1,(1,116,1),(0,0,0)); time.sleep(.05); ev(e1,(1,116,0),(0,0,0)); time.sleep(.6); 
    b=open(B+'/ui.log').read()
    if 'EXIT' in b: break
b=open(B+'/ui.log').read(); print(seed,n,'actions, after %.0f s'%(time.time()-t0),b[-300:] or 'alive', log[-6:] if 'EXIT' in b else '')
p.terminate(); subprocess.run(['pkill','-P',str(p.pid)]); p.wait()
