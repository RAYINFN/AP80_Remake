import numpy as np,subprocess,struct
def tune(sr,sec):
    exec_ns={}; n=int(sr*sec); o=np.zeros((n,2)); notes=[261.63,329.63,392,523.25,392,329.63,220,261.63,329.63,440,329.63,261.63]; t=np.arange(int(sr*1.6))/sr
    for i in range(int(sec/.25)):
        f=notes[i%12]; e=np.minimum(t/.008,1)*np.exp(-t*2.6); w=e*(np.sin(2*np.pi*f*t)+.35*np.sin(4*np.pi*f*t)+.12*np.sin(6*np.pi*f*t)); p=.5+.35*np.sin(i*.9); a=int(i*.25*sr); m=min(len(t),n-a); o[a:a+m,0]+=w[:m]*np.sqrt(1-p); o[a:a+m,1]+=w[:m]*np.sqrt(p)
    return (o*.2).astype('<f4')
S=20
def ff(x,sr,*a): return subprocess.run(['ffmpeg','-v','error','-f','f32le','-ar',str(sr),'-ac','2','-i','-',*a,'-'],input=x.tobytes(),capture_output=True,check=True).stdout
def wr(n,pk): open(n+'.pk','wb').write(b''.join(struct.pack('<HH',len(p),s)+p for p,s in pk)); print(n,len(pk),max(len(p) for p,_ in pk))
for sr in(44100,48000):
    k=str(sr//1000); x=tune(sr,S); x.tofile('ref%d.f32'%sr)
    b=ff(x,sr,'-c:a','sbc','-b:a','328k','-f','sbc'); l=[]; q=0
    while q<len(b):
        h=b[q:q+3]; bl=4*((h[1]>>4&3)+1); mode=h[1]>>2&3; sb=8 if h[1]&1 else 4; L=4+4*sb*(2 if mode else 1)//8+((bl*(2 if mode<2 else 1)*h[2]+(sb if mode==3 else 0)*(mode>=2)) if mode<2 else ((sb if mode==3 else 0)+bl*h[2])); 
        L=4+4*sb*(2 if mode else 1)//8+(((bl*(2 if mode else 1)*h[2]) if mode<2 else ((sb if mode==3 else 0)+bl*h[2]))+7)//8; l.append(b[q:q+L]); q+=L; ns=bl*sb
    wr('sbc'+k,[(bytes([len(l[i:i+5])])+b''.join(l[i:i+5]),ns*len(l[i:i+5])) for i in range(0,len(l),5)])
    b=ff(x,sr,'-c:a','aptx','-f','aptx'); wr('aptx'+k,[(b[i:i+640],len(b[i:i+640])) for i in range(0,len(b)//4*4,640)])
    b=ff(x,sr,'-c:a','aptx_hd','-f','aptx_hd'); wr('aptxhd'+k,[(b[i:i+660],len(b[i:i+660])//6*4) for i in range(0,len(b)//6*6,660)])
    b=ff(x,sr,'-c:a','aac','-b:a','256k','-f','latm','-smc-interval','1'); l=[]; q=0
    while q<len(b): n=(b[q+1]&0x1f)<<8|b[q+2]; l.append((b[q+3:q+3+n],1024)); q+=3+n
    wr('aac'+k,l)
for sr in(44100,48000,88200,96000):
    x=tune(sr,S); x.tofile('ref%d.f32'%sr); x=x[:len(x)//128*128]
    for q in(0,2):
        e=subprocess.run(['../ldac/enc_host',str(sr),str(q),'679'],input=x.tobytes(),capture_output=True,check=True).stdout; l=[]; p=0
        while p<len(e): n=e[p]<<8|e[p+1]; f=e[p+2]; l.append((bytes([f])+e[p+3:p+3+n],f*(256 if sr>50000 else 128))); p+=3+n
        wr('ldac%d_%d'%(sr//1000,q),l)
