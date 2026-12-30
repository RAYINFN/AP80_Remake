# two minutes of random operation:  echo 7 > /tmp/seed; bash run.sh fuzz 135
exec(open('/home/claude/emu/lib.py').read())
import random
R=random.Random(int(open('/tmp/seed').read()) if os.path.exists('/tmp/seed') else 1); first(); t0=time.time(); n=0
while time.time()-t0<105:
    k=R.random(); n+=1
    if k<.62: tap(R.randint(5,355),R.choice([R.randint(30,475),67,440,450,R.randint(115,400)]),R.choice([.05,.05,.15,.5]))
    elif k<.8: y=R.randint(120,440); path([(180,y),(180+R.randint(-20,20),R.randint(60,470))],dt=.012,w=R.choice([.05,.5]))
    elif k<.87: path([(R.randint(5,330),240),(R.randint(30,355),240)],dt=.012,w=.2)
    elif k<.9: path([(180,3),(180,R.randint(60,460))],dt=.015)
    elif k<.94: dn(R.randint(10,350),R.randint(120,470)); time.sleep(.65); up(); time.sleep(.3)
    elif k<.97: key(R.choice([114,115,163,164,165]))
    elif k<.985: key(116); time.sleep(.5); key(116); time.sleep(.7); path([(180,420),(180,60)],dt=.012)
    else: plug(R.randint(0,1)); time.sleep(1)
time.sleep(2); a=flips(); path([(180,3),(180,330)],w=1); shot('fuzz'); print('operations',n,'alive',flips()>a,'crashes',crashed())
