# the C library of the original recovery out of an image of its partition: rdlib.py MTD3 OUTDIR
import sys,zlib,lzma,struct,os
d=open(sys.argv[1],'rb').read(); n=struct.unpack('>I',d[12:16])[0]; k=zlib.decompressobj(31).decompress(d[64:64+n]); A=0x515198
assert k[A:A+6]==b'\xfd7zXZ\0','not the original recovery'
c=lzma.LZMADecompressor().decompress(k[A:]); os.makedirs(sys.argv[2],exist_ok=True); i=0; ino={}; want=[]
while True:
    h=[int(c[i+6+8*j:i+14+8*j],16) for j in range(13)]; name=c[i+110:i+110+h[11]-1].decode(); b=(i+110+h[11]+3)&~3; data=c[b:b+h[6]]; i=(b+h[6]+3)&~3
    if name=='TRAILER!!!': break
    if data: ino[h[0]]=data
    f=os.path.basename(name)
    if f in('ld-2.16.so','libc-2.16.so','libpthread-2.16.so') and h[1]>>12==8: want.append((f,h[0]))
for f,n in want: p=os.path.join(sys.argv[2],f); open(p,'wb').write(ino[n]); os.chmod(p,0o755)
for a,b in(('ld-2.16.so','ld.so.1'),('libc-2.16.so','libc.so.6'),('libpthread-2.16.so','libpthread.so.0')):
    p=os.path.join(sys.argv[2],b); os.path.lexists(p) or os.symlink(a,p)
assert len(want)==3
