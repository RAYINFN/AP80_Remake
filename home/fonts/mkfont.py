# The player's fonts from the PingFang files.  mkfont.py PINGFANG_DIR OLD_msyh.ttf OUTDIR
#  msyh.ttf    Medium, every character; what it lacks (Latin Ext-A/B, Greek, more Cyrillic, CJK Ext-A ...) comes from the font that was there before
#  bold.ttf    Bold for titles and figures: Latin, Greek, Cyrillic, kana, punctuation, GB 2312 + the traditional characters of Big5 level 1
import sys
from fontTools.ttLib import TTFont
from fontTools.subset import Subsetter,Options
src,old,out=sys.argv[1:4]
def sub(f,u):
    o=Options(); o.layout_features=[]; o.drop_tables+=['GSUB','GPOS','BASE','VORG','vhea','vmtx','meta','GDEF']; o.hinting=False; o.glyph_names=False; o.notdef_outline=True; o.name_IDs=[1,2,4,6]; o.recalc_bounds=False; s=Subsetter(o); s.populate(unicodes=u); s.subset(f)
def merge(f,g,extra):
    gs=f['glyf']; ho=f.getGlyphOrder(); cm={}
    gc=g.getBestCmap(); gg=g['glyf']
    names={}; todo=[gc[u] for u in extra]
    while todo:
        n=todo.pop()
        if n in names: continue
        names[n]='x_'+n; q=gg[n]
        if q.isComposite(): todo+=[c.glyphName for c in q.components]
    order=list(ho)
    for n,m in names.items():
        q=gg[n]
        if q.isComposite():
            for c in q.components: c.glyphName=names.get(c.glyphName,c.glyphName)
        order.append(m); gs.glyphs[m]=q; f['hmtx'].metrics[m]=g['hmtx'].metrics[n]
    f.setGlyphOrder(order); gs.glyphOrder=order
    from fontTools.ttLib.tables._c_m_a_p import cmap_format_12,cmap_format_4
    full=dict(f.getBestCmap()); full.update({u:names[gc[u]] for u in extra})
    t=[]
    for cls,pid,eid,lang in((cmap_format_4,3,1,0),(cmap_format_12,3,10,0)):
        c=cls(cls is cmap_format_4 and 4 or 12); c.platformID=pid; c.platEncID=eid; c.language=lang; c.format=4 if cls is cmap_format_4 else 12; c.reserved=0; c.length=0; c.nGroups=0
        c.cmap={u:n for u,n in full.items() if pid==3 and (eid==10 or u<0x10000)}; t.append(c)
    f['cmap'].tables=t
    f['maxp'].numGlyphs=len(order)
f=TTFont(src+'/PingFang-Medium.ttf'); g=TTFont(old); k=set(f.getBestCmap())
want=[u for u in g.getBestCmap() if u not in k and not 0xe000<=u<0xf900 and u<0x20000]
sub(f,k); merge(f,g,want); f.save(out+'/msyh.ttf')
def enc(c,a,b):
    r=set()
    for h in range(*a):
        for l in range(*b):
            try: r|=set(map(ord,bytes([h,l]).decode(c)))
            except UnicodeDecodeError: pass
    return r
u={x for x in k if x<0x2e80 or 0x3000<=x<0x3100 or x>=0xff00}|enc('gb2312',(0xa1,0xf8),(0xa1,0xff))|enc('big5',(0xa4,0xc7),(0x40,0xff))
f=TTFont(src+'/PingFang-Bold.ttf'); sub(f,u&k); f.save(out+'/bold.ttf')
