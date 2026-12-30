# mknand.py OUT ROOT.UBI ROOTPEBS TOTALPEBS
import sys
o,u,r,t=sys.argv[1],open(sys.argv[2],'rb').read(),int(sys.argv[3]),int(sys.argv[4]); assert len(u)<=r*131072
with open(o,'wb') as f:
    ff=b'\xff'*64; u=u+b'\xff'*(-len(u)%2048)
    for i in range(0,len(u),2048): f.write(u[i:i+2048]+ff)
    blk=b'\xff'*(64*2112); n=(1024*64-len(u)//2048); f.write(b'\xff'*2112*(n%64))
    for i in range(n//64): f.write(blk)
