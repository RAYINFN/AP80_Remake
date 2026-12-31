# tables for Chinese texts: GBK -> Unicode, and the order of the characters by their reading
import struct
from pypinyin import pinyin,Style
t=[]
for a in range(0x81,0xff):
    for b in range(0x40,0xff):
        try: c=bytes([a,b]).decode('gbk'); t.append(ord(c) if len(c)==1 else 0)
        except Exception: t.append(0)
gbk=struct.pack('<%dH'%len(t),*t)
r={}; 
for c in range(0x4e00,0x9fa6):
    p=pinyin(chr(c),style=Style.TONE3,neutral_tone_with_five=True)[0][0]
    if p==chr(c) or not p[0].isascii(): p='zzzz9'
    r[c]=p
lv={}
for a in range(0xb0,0xd8):
    for b in range(0xa1,0xff):
        try: lv[ord(bytes([a,b]).decode('gb2312'))]=0
        except Exception: pass
o=sorted(r,key=lambda c:(r[c][:-1],r[c][-1],lv.get(c,1),c)); rank={c:i for i,c in enumerate(o)}
first=[0]*26
for i in range(26): first[i]=next((k for k,c in enumerate(o) if r[c][0]>=chr(97+i)),len(o))
tab=struct.pack('<26H',*first)+struct.pack('<%dH'%len(o),*[rank[c] for c in range(0x4e00,0x9fa6)])
open('zh.tab','wb').write(gbk+tab); print(len(gbk),len(tab),first,''.join(chr(c) for c in o[:12]))
