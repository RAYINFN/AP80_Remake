# where two files of the same length differ, by words: bindiff.py OLD NEW   (made fw/PATCHES.txt)
import sys
a,b=(open(f,'rb').read() for f in sys.argv[1:3]); assert len(a)==len(b); i=0
while i<len(a):
    if a[i]==b[i]: i+=1; continue
    j=i
    while j<len(a) and a[j:j+4]!=b[j:j+4]: j+=1
    s=i&~3; e=(j+3)&~3; print('%06x: %s -> %s'%(s,a[s:e].hex(' ',4),b[s:e].hex(' ',4))); i=e
