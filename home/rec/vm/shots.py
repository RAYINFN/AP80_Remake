import sys
from PIL import Image,ImageDraw
d=open('/home/claude/rec/vm/shots.img','rb').read(); S=[]
for i in range(len(d)//691200):
    b=d[i*691200:(i+1)*691200]
    if any(b[::997]): S.append((i,Image.frombytes('RGB',(480,360),b,'raw','BGRX').transpose(Image.ROTATE_270)))
S=S[::max(1,len(S)//14+1)]+S[-1:]; c=8; w=Image.new('RGB',(c*250,(len(S)+c-1)//c*345),(90,0,90)); D=ImageDraw.Draw(w)
for k,(i,im) in enumerate(S): w.paste(im.resize((240,320)),(k%c*250,k//c*345+16)); D.text((k%c*250+4,k//c*345+2),str(i),fill='white')
w.save('/tmp/r2.png')
