# several pictures of /tmp/wd side by side: sheet.py OUT.png NAME...
import sys
from PIL import Image,ImageDraw
n=sys.argv[2:]; c=min(5,len(n)); w=Image.new('RGB',(c*370,(len(n)+c-1)//c*510),(90,0,90)); d=ImageDraw.Draw(w)
for i,k in enumerate(n): w.paste(Image.open('/tmp/wd/%s.png'%k),(i%c*370,i//c*510+20)); d.text((i%c*370+4,i//c*510+4),k,fill='white')
w.save(sys.argv[1])
