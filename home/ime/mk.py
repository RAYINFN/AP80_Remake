# dictionary of the pinyin input: jieba word list (MIT) + pypinyin readings (MIT). usage: mk.py FONT OUT
import sys,os,math,struct,warnings; warnings.simplefilter('ignore')
import jieba,pypinyin,opencc
from pypinyin import lazy_pinyin,pinyin,Style
from fontTools.ttLib import TTFont
cm=set(TTFont(sys.argv[1]).getBestCmap()); D={}
for l in open(os.path.join(os.path.dirname(jieba.__file__),'dict.txt'),encoding='utf8'):
    p=l.split()
    if len(p)>=2 and all(0x4e00<=ord(c)<=0x9fff for c in p[0]) and all(ord(c) in cm for c in p[0]): D[p[0]]=int(p[1])
for w in '歌单 专辑 粤语 无损 摇滚 流行 民谣 爵士 古典 轻音乐 纯音乐 原声 翻唱 现场 收藏 最爱 开车 跑步 睡前 助眠 健身 怀旧 经典 日语 韩语 英文 国语 华语 新建 文件夹 备份 下载 音乐 有声书 播客 电子书 蓝牙 播放列表 歌手 单曲 动漫 游戏 影视 说唱 电音 放松 学习 工作 旅行 抖音 网易云'.split(): D[w]=max(D.get(w,0),900)
# spoken words that a newspaper word list rates too low
for f,l in ((60000,'你好 谢谢 什么 怎么 没有 可以 喜欢 知道 我们 你们 他们 这个 那个 现在 今天 明天 昨天 晚上 早上 还是 就是 因为 所以 但是 如果 时候 自己 朋友 大家 东西 事情 开心 快乐 生日 音乐 手机 电脑 电影 歌曲 我爱你 爱你 想你 好听 好的'),(20000,'你好吗 好吗 是吗 对吗 晚安 早安 再见 拜拜 加油 哈哈 哈哈哈 宝贝 老婆 老公 妈妈 爸爸 哥哥 姐姐 弟弟 妹妹 我的 你的 他的 她的 我们的 不是 不要 不想 不会 想要 一个 一起 一直 有点 真的 觉得 为什么 怎么样 多少 哪里 这里 那里 这样 那样 周末 周一 周二 周三 周四 周五 周六 周日 下班 上班 上学 放学 通勤 学习 睡觉 安静 伤感 悲伤 治愈 浪漫 夏天 冬天 春天 秋天 下雨 雨天 夜晚 深夜 咖啡 旅行 回家 路上 车载 循环 播放 列表 歌手 我的最爱 我的歌单 喜欢的歌 常听 新歌 老歌 情歌 儿歌 舞曲 电子 说唱 摇滚 民谣 钢琴 吉他 低音 高音 人声 女声 男声 耳机 音效 预设 均衡 测试 临时 其他 其它 默认 未命名')):
    for w in l.split(): D[w]=max(D.get(w,0),f)
for c,f in zip('吗呢吧啊你我他她的了是在不好哦嗯呀啦',(40000,40000,40000,30000,200000,300000,200000,100000,900000,400000,500000,300000,400000,60000,9000,9000,9000,9000)): D[c]=max(D.get(c,0),f)
tot={}
for w,f in D.items():
    for c in w: tot[c]=tot.get(c,0)+f
def norm(s): return s.replace('ü','v').replace('u:','v')
SY=set()
sing={}
for cp in sorted(cm):
    if not 0x4e00<=cp<=0x9fff: continue
    c=chr(cp)
    try: c.encode('gb2312'); ok=1
    except UnicodeError: ok=tot.get(c,0)>300
    if not ok: continue
    r=[]; 
    for x in pinyin(c,style=Style.NORMAL,heteronym=True,errors='ignore')[0] if pinyin(c,style=Style.NORMAL,heteronym=True,errors='ignore') else []:
        x=norm(x)
        if x not in r and x.isascii() and x.isalpha(): r.append(x)
    m=norm(lazy_pinyin(c)[0]); r=[m]+[x for x in r if x!=m]; sing[c]=r[:4]
VAL=set(open(os.path.dirname(sys.argv[0])+'/syl.txt').read().split())
# how often a reading of a character occurs in words
rd={}
words=sorted(((w,f) for w,f in D.items() if 2<=len(w)<=6),key=lambda t:-t[1])[:62000]
def W(f): return max(0,min(31,round(math.log2(f+1)*1.65)))
ent=[]
for w,f in words:
    r=[norm(x) for x in lazy_pinyin(w)]
    if len(r)!=len(w) or any(x not in VAL for x in r): continue
    for c,x in zip(w,r): rd[(c,x)]=rd.get((c,x),0)+f
    ent.append((w,r,W(f)))
for c,r in sing.items():
    al=sum(rd.get((c,x),0) for x in r)+1
    for i,x in enumerate(r):
        if x not in VAL: continue
        f=(D.get(c,0)+.08*tot.get(c,0))*(1 if i==0 else min(1,rd.get((c,x),0)/al*1.0+.002))
        ent.append((c,[x],W(f)))
SY=sorted({x for e in ent for x in e[1]}); si={s:i for i,s in enumerate(SY)}
PR=sorted({(si[x],ord(c)) for e in ent for c,x in zip(e[0],e[1])}); pi={p:i for i,p in enumerate(PR)}
b=[[] for _ in SY]
for w,r,q in ent: b[si[r[0]]].append((-q,len(w),[pi[(si[x],ord(c))] for c,x in zip(w,r)]))
st=opencc.OpenCC('s2t'); T=[(ord(c),ord(st.convert(c))) for c in sorted(sing) if len(st.convert(c))==1 and st.convert(c)!=c and ord(st.convert(c)) in cm]
blob=b''; idx=[]
for l in b:
    idx.append(len(blob)//2); l.sort(key=lambda t:(t[0],t[1]))
    for q,n,p in l: blob+=struct.pack('<H%dH'%n,n|(-q)<<3,*p)
idx.append(len(blob)//2)
o=struct.pack('<4s5I',b'PY01',len(SY),len(PR),len(blob)//2,len(T),0)+b''.join(s.encode().ljust(8,b'\0') for s in SY)+struct.pack('<%dI'%len(idx),*idx)+b''.join(struct.pack('<HH',*p) for p in PR)+b''.join(struct.pack('<HH',*t) for t in T)+blob
open(sys.argv[2],'wb').write(o); print(len(SY),'syllables',len(PR),'readings',len(ent),'entries',len(T),'traditional',len(o),'bytes')
