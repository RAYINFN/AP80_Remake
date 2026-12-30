# new recovery image: the original recovery kernel, its built-in root file system replaced.  mkrec.py ORIG_MTD3 PROGRAM LIBDIR OUT
import sys,zlib,struct,lzma,subprocess,os,time
src,prog,lib,out=sys.argv[1:5]; d=open(src,'rb').read(); sz=struct.unpack('>I',d[12:16])[0]; k=bytearray(zlib.decompressobj(31).decompress(d[64:64+sz]))
A=0x515198; assert k[A:A+6]==b'\xfd7zXZ\0'; x=lzma.LZMADecompressor(); x.decompress(bytes(k[A:])); used=len(k)-A-len(x.unused_data); room=(used+3)&~3; assert struct.unpack_from('<I',k,A+room)[0]==used
o=bytearray(); ino=[300]
def ent(n,mode,data=b'',rdev=(0,0)):
    ino[0]+=1; nm=n.encode()+b'\0'; f=(ino[0],mode,0,0,1,0,len(data),0,0,rdev[0],rdev[1],len(nm),0); o.extend(b'070701'+b''.join(b'%08X'%v for v in f)+nm); o.extend(b'\0'*(-len(o)%4)); o.extend(data); o.extend(b'\0'*(-len(o)%4))
for p in('dev','proc','sys','lib','sd','data','root','bin','mnt'): ent(p,0o40755)
ent('dev/console',0o20600,rdev=(5,1)); ent('dev/null',0o20666,rdev=(1,3)); ent('init',0o100755,open(prog,'rb').read())
for f,l in(('ld-2.16.so','ld.so.1'),('libc-2.16.so','libc.so.6'),('libpthread-2.16.so','libpthread.so.0')): ent('lib/'+f,0o100755,open(lib+'/'+f,'rb').read()); ent('lib/'+l,0o120777,f.encode())
ent('TRAILER!!!',0)
o.extend(b'\0'*(-len(o)%512))
c=lzma.compress(bytes(o),format=lzma.FORMAT_XZ,check=lzma.CHECK_CRC32,filters=[{'id':lzma.FILTER_LZMA2,'preset':9|lzma.PRESET_EXTREME,'dict_size':1<<20}])
print('root fs',len(o),'packed',len(c),'room',used); assert len(c)<=used
k[A:A+used]=c+b'\0'*(used-len(c)); struct.pack_into('<I',k,A+room,len(c))
# panel: frames start at line 185 of its scan (as the system does it), and waiting for a free buffer takes 0.5 ms steps, not 20
import struct as S
def w(a): return S.unpack_from('<I',k,a-0x80010000)[0]
T=0x804c3230; assert [w(T+4*i) for i in range(14)]==[0,0xbc00,1,0x300,0,0xbd00,1,0,0,0x4400,1,0,1,0]; S.pack_into('<I',k,T+44-0x80010000,185)
L=0x8020d8dc; assert [w(L+4*i) for i in range(7)]==[0x28430002,0x1460fff5,0x24430002,0x0c011555,0x24040002,0x1000fff0,0x1021] and [w(0x800455dc+4*i) for i in range(4)]==[0x27bdffe0,0xafbf001c,0x8f820000,0x24030002]
for i,v in enumerate((0x28430002,0x1460fff4,0x240503e8,0x0c000000|(0x455dc>>2),0x240401f4,0x1000fff0,0x1021)): S.pack_into('<I',k,L+4*i-0x80010000,v)
g=subprocess.run(['gzip','-9n'],input=bytes(k),stdout=subprocess.PIPE,check=True).stdout
h=bytearray(d[:64]); h[4:8]=b'\0'*4; struct.pack_into('>2I',h,8,int(os.environ.get('SOURCE_DATE_EPOCH',time.time())),len(g)); struct.pack_into('>I',h,24,zlib.crc32(g)); h[32:64]=b'AP80-Recovery-1'.ljust(32,b'\0'); struct.pack_into('>I',h,4,zlib.crc32(bytes(h)))
u=bytes(h)+g; u+=b'\xff'*(-len(u)%2048); assert len(u)<0x500000; open(out,'wb').write(u); print(out,len(u))
