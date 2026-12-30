# uses of a string: ref.py NAME...   (lui/addiu pairs within one routine)
import sys,re
d=open('/home/claude/fw/new/usr/bin/hiby_player','rb').read(); T=open('/tmp/new.dis').read().split('\n')
for n in sys.argv[1:]:
    i=-1; b=n.encode()+b'\0'
    while (i:=d.find(b,i+1))>=0:
        if d[i-1:i]!=b'\0': continue
        a=i+(0x400000 if i<0x67d000 else 0x410000); lo=a&0xffff; lo=lo-65536 if lo>=32768 else lo; hi=(a-lo)>>16; pat=re.compile(r'^([0-9a-f]+):.*(?:addiu|lw) .*,%d$'%lo); r=[]
        for k,l in enumerate(T):
            m=pat.match(l)
            if m:
                for j in range(max(0,k-400),k):
                    if 'lui' in T[j] and T[j].endswith(',0x%x'%hi): r.append(m[1]); break
        import struct; p=struct.pack('<I',a); q=[]; j=-1
        while (j:=d.find(p,j+1))>=0: q.append('*%x'%(j+(0x400000 if j<0x67d000 else 0x410000)))
        print(n,hex(a),' '.join(r[:14]),' '.join(q[:4]))
