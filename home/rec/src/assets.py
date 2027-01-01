# text and icons as 8 bit masks -> assets.h
from PIL import Image,ImageDraw,ImageFont
import subprocess,io,os
# the same letters as in the system: PingFang, Medium for text, Bold for headings
PF=os.environ.get('PINGFANG','/home/claude/font_in')+'/PingFang-%s.ttf'; R=PF%'Medium'; B=PF%'Bold'
T={ 'title':('恢复模式',26,B), 'v_sys':('系统版本',15,R),'v_bad':('系统已损坏',15,B),
 'm_off':('关机',22,R),'m_boot':('重启',22,R),'m_up':('应用更新',22,R),'m_reset':('恢复出厂设置',22,R),
 'q_up':('应用更新',26,B),'q_up1':('将使用 SD 卡根目录中的',18,R),'q_up2':('update.upt 更新系统。',18,R),'q_up3':('更新期间请勿关机或拔出 SD 卡。',17,R),
 'q_rs':('恢复出厂设置',26,B),'q_rs1':('所有设置将被重置，内部存储中的',18,R),'q_rs2':('全部文件将被删除。',18,R),'q_rs3':('此操作无法撤销，请先备份数据。',17,R),
 'b_no':('取消',22,R),'b_yes':('开始更新',22,R),'b_wipe':('全部删除',22,R),'b_retry':('重试',18,R),'b_back':('返回',18,R),
 'q_logo':('更换开机画面',26,B),'q_stock':('恢复原厂开机画面',26,B),
 'q_stock1':('将第一屏恢复为原厂标志。',18,R),
 'q_logo2':('需要本机的 mtd1.bin 原始备份。',18,R),'q_logo3':('写入期间请勿关机或拔出 SD 卡。',17,R),
 'b_logo':('确认更换',22,R),'b_stock':('确认恢复',22,R),'e_logo':('操作未完成，请保留原始备份',18,R),
 'e_file':('SD 卡中没有 update.upt',18,R),'e_bad':('更新包已损坏或不适用于本机',18,R),'e_card':('SD 卡读取失败',18,R),'e_flash':('更新没有完成，请重试',18,R),'e_reset':('恢复出厂设置失败',18,R) }
S=lambda b,w=2:'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="%s" stroke-linecap="round" stroke-linejoin="round">%s</svg>'%(w,b)
import math
def P(r,d): t=math.radians(d); return 12+r*math.cos(t),12+r*math.sin(t)
E_=-48; R_=7.6; x0,y0=P(R_,E_+78); x1,y1=P(R_,E_); t=math.radians(E_); tx,ty=-math.sin(t),math.cos(t); nx,ny=math.cos(t),math.sin(t)
q=lambda f,n:'%.2f %.2f'%(x1+tx*f+nx*n,y1+ty*f+ny*n)
ARROW=('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path d="M%.2f %.2fA%s %s 0 1 1 %.2f %.2f" fill="none" stroke="#fff" stroke-width="2.1" stroke-linecap="round"/><path d="M%sL%sL%sZ" fill="#fff" stroke="#fff" stroke-width=".6" stroke-linejoin="round"/></svg>'%(x0,y0,R_,R_,x1,y1,q(5.2,-.9),q(-.9,3.9),q(-.9,-3.5)))
I={ 'i_off':(S('<path d="M12 3.5v8"/><path d="M7.2 6.6a7.6 7.6 0 1 0 9.6 0"/>'),28,28),
 'i_boot':(ARROW,28,28),
 'i_up':(S('<path d="M12 4v10.5"/><path d="M7.6 10.4 12 14.8l4.4-4.4"/><path d="M5 19.5h14"/>'),28,28),
 'i_reset':(S('<path d="M5 7.2h14"/><path d="M9.3 7V4.8h5.4V7"/><path d="M6.8 7.4l.9 12.1h8.6l.9-12.1"/><path d="M10.4 11v5M13.6 11v5"/>'),28,28),
 'i_sd':('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 120" fill="none" stroke="#fff" stroke-width="5" stroke-linejoin="round" stroke-linecap="round"><path d="M34 6h46a10 10 0 0 1 10 10v88a10 10 0 0 1-10 10H16a10 10 0 0 1-10-10V34z"/><path d="M36 22v16M50 22v16M64 22v16M78 22v16"/></svg>',96,120),
 'i_warn':(S('<circle cx="12" cy="12" r="9"/><path d="M12 7.4v5.6"/><path d="M12 16.4v.1"/>',1.7),72,72) }
out=['/* made by assets.py */','struct img{ short w,h; const unsigned char*a; };']; tot=0
def emit(n,im):
    global tot; d=im.tobytes(); tot+=len(d); out.append('static const unsigned char d_%s[]={%s};\nstatic const struct img %s={%d,%d,d_%s};'%(n,','.join(map(str,d)),n,im.width,im.height,n))
# light text on dark: coverage lifted a little, like in the system (files.c)
def lift(i): v=i/255; s=v**.5; return int((v*.5+s*.5*(.5+.5*v)+v*.25*(1-v))*255+.5)
def draw(s,F,w):
    a,d=F.getmetrics(); im=Image.new('L',(w,a+d)); ImageDraw.Draw(im).text((0,0),s,font=F,fill=255); return im.point(lift)
for n,(s,z,f) in T.items():
    F=ImageFont.truetype(f,z,layout_engine=ImageFont.Layout.BASIC); w=int(F.getlength(s)+1.99); h=F.getbbox('国'); emit(n,draw(s,F,w).crop((0,h[1]-2,w,h[3]+3)))
# letters for the version number
F=ImageFont.truetype(R,15,layout_engine=ImageFont.Layout.BASIC); h=F.getbbox('国'); L='0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.-_+'
for k,c in enumerate(L): emit('g_%d'%k,draw(c,F,max(1,round(F.getlength(c)))).crop((0,h[1]-2,max(1,round(F.getlength(c))),h[3]+3)))
out.append('static const char gl_set[]="%s"; static const struct img*const gl[]={%s};'%(L,','.join('&g_%d'%k for k in range(len(L)))))
for n,(s,w,h) in I.items():
    p=subprocess.run(['rsvg-convert','-w',str(w),'-h',str(h)],input=s.encode(),stdout=subprocess.PIPE,check=True).stdout; emit(n,Image.open(io.BytesIO(p)).convert('RGBA').split()[3])
open('assets.h','w').write('\n'.join(out)+'\n'); print(tot,'bytes')
