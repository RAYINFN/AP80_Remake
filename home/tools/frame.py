# puts a 360 x 480 screenshot into a drawing of the player: frame.py IN.png OUT.png
# body 58 x 49 mm, screen 49.8 x 37.3 mm a little left of the middle, wheel and three buttons on the right. No marks, no lettering.
import sys
from PIL import Image,ImageDraw,ImageFilter,ImageChops
S=4; P=9.64                       # finer grid; screen pixels in a millimetre
BW,BH=int(49*P),int(58*P); M=60   # body, margin
def go(src,dst,out=2):
    W,H=(BW+2*M)*S,(BH+2*M)*S; X=lambda v:int((v+M)*S)
    def mask(box,r):
        m=Image.new('L',(W,H),0); ImageDraw.Draw(m).rounded_rectangle([X(v) for v in box],int(r*S),fill=255); return m
    def grad(stops,axis=0):       # colours along x (0) or y (1)
        n=W if axis==0 else H; g=Image.new('RGB',(n,1) if axis==0 else (1,n)); px=g.load()
        for i in range(n):
            t=(i/S-M)/(BW if axis==0 else BH); t=min(max(t,0),1)
            for (a,c),(b,d) in zip(stops,stops[1:]):
                if a<=t<=b: k=(t-a)/(b-a); v=tuple(int(p+(q-p)*k) for p,q in zip(c,d)); break
            px[(i,0) if axis==0 else (0,i)]=v
        return g.resize((W,H))
    img=Image.new('RGBA',(W,H),(0,0,0,0))
    def lay(m,col): 
        c=col if isinstance(col,Image.Image) else Image.new('RGB',(W,H),col); l=c.convert('RGBA'); l.putalpha(m); img.alpha_composite(l)
    # a notch in the right edge holds the wheel; the keys stand out a little
    cut=mask((BW-15,62,BW+40,208),12); body=ImageChops.subtract(mask((0,0,BW,BH),20),cut)
    sh=body.filter(ImageFilter.GaussianBlur(16*S)).point(lambda v:int(v*.42)); lay(ImageChops.offset(sh,0,14*S),(0,0,0))
    for y in(256,326,396):
        lay(mask((BW-6,y,BW+5,y+48),3),grad([(0,(90,93,98)),(.98,(84,87,92)),(1,(140,144,150))]))
    # wheel, in the shade of its notch
    lay(ImageChops.multiply(cut,mask((0,0,BW-1,BH),20)),(12,12,14)); wh=mask((BW-34,68,BW+7,202),9); lay(wh,grad([(0,(40,42,46)),(.955,(46,48,52)),(.985,(150,154,160)),(1,(70,73,78))]))
    ri=Image.new('L',(W,H),0); d=ImageDraw.Draw(ri)
    for i in range(29):
        y=69+i*4.7; d.rectangle([X(BW-34),X(y),X(BW+7),X(y+1.9)],fill=int(210-90*(1-abs(i-14)/14)))
    lay(ImageChops.multiply(wh,ri),(18,19,21))
    lay(body,grad([(0,(92,96,102)),(.03,(150,154,160)),(.08,(74,77,82)),(.9,(58,60,65)),(.97,(128,132,138)),(1,(72,75,80))]))
    lay(ImageChops.subtract(mask((2.2,2.2,BW-2.2,BH-2.2),18),mask((BW-17.2,59.8,BW+40,210.2),13)),grad([(0,(44,46,50)),(.5,(36,38,41)),(1,(26,27,30))],1))
    # glass and picture
    x0,y0=36,(BH-480)//2; lay(mask((x0-22,y0-26,x0+360+22,y0+480+26),15),(8,9,11)); lay(mask((x0-22,y0-26,x0+360+22,y0+480+26),15),grad([(0,(20,21,24)),(.4,(9,10,12)),(1,(6,7,8))],1))
    p=Image.open(src).convert('RGB').resize((360*S,480*S),Image.LANCZOS); m=mask((x0,y0,x0+360,y0+480),3); l=Image.new('RGB',(W,H)); l.paste(p,(X(x0),X(y0))); lay(m,l)
    img.resize((W*out//S,H*out//S),Image.LANCZOS).save(dst,optimize=True)
if __name__=='__main__': go(*sys.argv[1:3])
