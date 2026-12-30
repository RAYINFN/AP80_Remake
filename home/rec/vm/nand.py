# whole chip as on the device: nand.py OUT UBOOT KERNEL RECOVERY ROOT.UBI
import sys
o,ub,k,r,u=sys.argv[1:6]; img=bytearray(b'\xff'*(128<<20))
for f,a in((ub,0),(k,0x300000),(r,0x900000),(u,0x1000000)):
    d=open(f,'rb').read(); img[a:a+len(d)]=d
ff=b'\xff'*64
with open(o,'wb') as g:
    for i in range(0,len(img),2048): g.write(img[i:i+2048]+ff)
