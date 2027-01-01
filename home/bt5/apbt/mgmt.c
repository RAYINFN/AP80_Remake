/* The radio: switched on, visible, pairing, the keys of known devices. The kernel's management channel does the work, no daemon in between. */
#include "ap.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#define AF_BT 31
struct hci{ u16 fam,dev,ch; }; struct l2{ u16 fam,psm; u8 ba[6]; u16 cid; u8 type; };
#pragma pack(push,1)
struct hd{ u16 op,ix,len; }; struct key{ u8 ba[6],at,type,val[16],pin; };
#pragma pack(pop)
u8 my_ba[6]; static int ms=-1,ix; static char dir_[64]; static struct key keys[32]; static int nk; static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv=PTHREAD_COND_INITIALIZER; static int ack_op,ack_st,ack_n; static u8 ack_d[512];
const char*ba_s(const u8*b){ static char s[4][20]; static int k; char*o=s[k++&3]; snprintf(o,20,"%02X:%02X:%02X:%02X:%02X:%02X",b[5],b[4],b[3],b[2],b[1],b[0]); return o; }
static void keys_save(void){ char p[96],q[96]; mkdir(dir_,0700); snprintf(p,96,"%s/keys.new",dir_); snprintf(q,96,"%s/keys",dir_); int f=open(p,O_WRONLY|O_CREAT|O_TRUNC,0600); if(f<0) return; int ok=write(f,keys,nk*sizeof*keys)==(ssize_t)(nk*sizeof*keys); fsync(f); close(f); if(ok) rename(p,q); }
static void keys_load(void){ char q[96]; snprintf(q,96,"%s/keys",dir_); int f=open(q,O_RDONLY); if(f<0) return; int n=read(f,keys,sizeof keys); close(f); nk=n>0?n/(int)sizeof*keys:0; }
/* devices that were paired with the former service (BlueZ 4: one line "address key type length" each) stay paired; they come before the own ones */
static void keys_import(void){ char q[96],l[200]; snprintf(q,96,"%s/imported",dir_); if(!access(q,F_OK)) return; mkdir(dir_,0700); close(open(q,O_WRONLY|O_CREAT,0600)); const u8*m=my_ba; snprintf(q,96,"/var/lib/bluetooth/%02X:%02X:%02X:%02X:%02X:%02X/linkkeys",m[5],m[4],m[3],m[2],m[1],m[0]); FILE*f=fopen(q,"r"); if(!f) return; int got=0; while(nk<32&&fgets(l,200,f)){ unsigned a[6]; char h[33]; int ty,pl; if(sscanf(l,"%2x:%2x:%2x:%2x:%2x:%2x %32[0-9a-fA-F] %d %d",a+5,a+4,a+3,a+2,a+1,a,h,&ty,&pl)!=9||strlen(h)!=32||ty<0||ty>8) continue; struct key k={0}; for(int i=0;i<6;i++) k.ba[i]=a[i]; for(int i=0;i<16;i++){ unsigned x; sscanf(h+2*i,"%2x",&x); k.val[i]=x; } k.type=ty; k.pin=pl; int i=0; while(i<nk&&memcmp(keys[i].ba,k.ba,6)) i++; if(i<nk) continue; memmove(keys+1,keys,nk*sizeof*keys); keys[0]=k; nk++; got++; } fclose(f); if(got) keys_save(); if(got) say("沿用已配对的设备 %d 个\n",got); }
/* ---- what is known of the devices around ---- names and kinds are kept in a file beside the keys */
#define ND 48
static struct dev dv[ND]; static int nd; volatile int dev_gen; volatile int mg_scan_on; int mg_wake=-1; static void chg(void){ __sync_fetch_and_add(&dev_gen,1); if(mg_wake>=0){ ssize_t r=write(mg_wake,"d",1); (void)r; } }
static struct dev*dv_get(const u8*ba,int add){ for(int i=0;i<nd;i++) if(!memcmp(dv[i].ba,ba,6)) return dv+i; if(!add) return 0; if(nd==ND){ int i=0; while(i<nd&&(dv[i].paired||dv[i].conn)) i++; if(i==nd) return 0; memmove(dv+i,dv+i+1,(--nd-i)*sizeof*dv); } struct dev*d=dv+nd++; memset(d,0,sizeof*d); memcpy(d->ba,ba,6); return d; }
static void devs_save(void){ char p[96],q[96]; snprintf(p,96,"%s/devs.new",dir_); snprintf(q,96,"%s/devs",dir_); mkdir(dir_,0700); FILE*f=fopen(p,"w"); if(!f) return; for(int i=0;i<nd;i++) if(dv[i].paired) fprintf(f,"%s %x %s\n",ba_s(dv[i].ba),dv[i].cls,dv[i].name); fflush(f); fsync(fileno(f)); int e=ferror(f); fclose(f); if(!e) rename(p,q); }
static int ba_p(const char*s,u8*b){ unsigned a[6]; if(sscanf(s,"%2x:%2x:%2x:%2x:%2x:%2x",a+5,a+4,a+3,a+2,a+1,a)!=6) return 0; for(int i=0;i<6;i++) b[i]=a[i]; return 1; }
static void devs_load(void){ char q[96],l[256]; for(int i=nk-1;i>=0;i--){ struct dev*d=dv_get(keys[i].ba,1); if(d) d->paired=1; } snprintf(q,96,"%s/devs",dir_); FILE*f=fopen(q,"r"); if(f){ while(fgets(l,256,f)){ u8 b[6]; unsigned c; int k=0; if(!ba_p(l,b)||sscanf(l+18,"%x %n",&c,&k)<1) continue; struct dev*d=dv_get(b,0); if(!d) continue; d->cls=c; char*n=l+18+k; n[strcspn(n,"\n")]=0; snprintf(d->name,80,"%.79s",n); } fclose(f); }
    /* BlueZ 4 kept "address name" and "address 0xclass" */
    const u8*m=my_ba; for(int k=0;k<2;k++){ snprintf(q,96,"/var/lib/bluetooth/%02X:%02X:%02X:%02X:%02X:%02X/%s",m[5],m[4],m[3],m[2],m[1],m[0],k?"classes":"names"); if(!(f=fopen(q,"r"))) continue; while(fgets(l,256,f)){ u8 b[6]; if(!ba_p(l,b)||strlen(l)<19) continue; struct dev*d=dv_get(b,0); if(!d) continue; char*n=l+18; n[strcspn(n,"\n")]=0; if(!k&&!*d->name) snprintf(d->name,80,"%.79s",n); if(k&&!d->cls) d->cls=strtoul(n,0,16); } fclose(f); } }
int mg_devs(struct dev*o,int max){ pthread_mutex_lock(&mu); int n=nd<max?nd:max; memcpy(o,dv,n*sizeof*o); pthread_mutex_unlock(&mu); return n; }
int mg_dev(const u8*ba,struct dev*o){ pthread_mutex_lock(&mu); struct dev*d=dv_get(ba,0); if(d) *o=*d; pthread_mutex_unlock(&mu); return d!=0; }
void mg_busy(const u8*ba,int b){ pthread_mutex_lock(&mu); struct dev*d=dv_get(ba,b!=0); if(d&&d->busy!=b){ d->busy=b; chg(); } pthread_mutex_unlock(&mu); }
void mg_tried(const u8*ba,int n){ pthread_mutex_lock(&mu); struct dev*d=dv_get(ba,0); if(d) d->tries+=n; pthread_mutex_unlock(&mu); }
int mg_known(u8*ba){ int r=0; pthread_mutex_lock(&mu); if(nk){ memcpy(ba,keys[nk-1].ba,6); r=1; } pthread_mutex_unlock(&mu); return r; }      /* the last one that was paired or used */
void mg_touch(const u8*ba){ pthread_mutex_lock(&mu); int i=0; while(i<nk&&memcmp(keys[i].ba,ba,6)) i++; if(i<nk-1){ struct key k=keys[i]; memmove(keys+i,keys+i+1,(nk-1-i)*sizeof*keys); keys[nk-1]=k; keys_save(); } struct dev*d=dv_get(ba,0); if(d&&d!=dv+nd-1){ struct dev t=*d; memmove(d,d+1,(dv+nd-1-d)*sizeof*dv); dv[nd-1]=t; chg(); } pthread_mutex_unlock(&mu); }
static void put(int op,const void*d,int n){ u8 b[1200]; struct hd h={op,ix,n}; if(n>1100) return; memcpy(b,&h,6); memcpy(b+6,d,n); if(write(ms,b,6+n)<0&&verbose) say("mgmt %x: %s\n",op,strerror(errno)); }
static int wait_=6; static int cmd(int op,const void*d,int n){ struct timespec t; pthread_mutex_lock(&mu); ack_op=op; ack_st=-1; pthread_mutex_unlock(&mu); put(op,d,n); clock_gettime(CLOCK_REALTIME,&t); t.tv_sec+=wait_; pthread_mutex_lock(&mu); while(ack_st<0) if(pthread_cond_timedwait(&cv,&mu,&t)) break; int r=ack_st; ack_op=0; pthread_mutex_unlock(&mu); if(verbose&&r) say("mgmt %x -> %d\n",op,r); return r; }
static int cmd1(int op,int v){ u8 b=v; return cmd(op,&b,1); }
static void name_of(const u8*e,int n,char*o,int z){ o[0]=0; for(int i=0;i+1<n&&e[i]&&i+1+e[i]<=n;i+=1+e[i]) if(e[i+1]==9||(e[i+1]==8&&!o[0])){ int l=e[i]-1; if(l>=z) l=z-1; memcpy(o,e+i+2,l); o[l]=0; for(char*q=o;*q;q++) if((u8)*q<32||*q==127) *q=' '; } }
static u32 cls_of(const u8*e,int n){ for(int i=0;i+1<n&&e[i]&&i+1+e[i]<=n;i+=1+e[i]) if(e[i+1]==0x0d&&e[i]>=4) return e[i+2]|e[i+3]<<8|e[i+4]<<16; return 0; }
/* Linux 3.10 sends the requesting socket a Disconnect command reply
 * and skips it when broadcasting Device Disconnected. Both paths must
 * retire the ACL flag, without changing pairing or a new connect request. */
enum { MG_CMD_COMPLETE=1, MG_CMD_STATUS=2, MG_DISCONNECT=0x14,
       MG_SUCCESS=0, MG_NOT_CONNECTED=2 };
static void link_down(const u8 *ba){
    pthread_mutex_lock(&mu);
    struct dev *v=dv_get(ba,0);
    if(v && v->conn){
        v->conn=0;
        chg();
    }
    pthread_mutex_unlock(&mu);
}
static void*rd(void*x){ static u8 b[2048]; for(;;){ int n=read(ms,b,sizeof b); if(n<0&&errno==EINTR) continue; if(n<6) return 0; struct hd h; memcpy(&h,b,6); u8*d=b+6; n-=6; if(n>h.len) n=h.len; if(h.ix!=ix&&h.ix!=0xffff) continue; switch(h.op){
    case MG_CMD_COMPLETE: case MG_CMD_STATUS:
        if(n>=3){
            int op=d[0]|d[1]<<8;
            /* Reply: opcode (2), status (1), address (6), type (1). */
            if(h.op==MG_CMD_COMPLETE && op==MG_DISCONNECT && n>=10 &&
               (d[2]==MG_SUCCESS || d[2]==MG_NOT_CONNECTED))
                link_down(d+3);
            pthread_mutex_lock(&mu);
            if(op==ack_op){
                ack_st=d[2];
                ack_n=n-3>512?512:n-3;
                memcpy(ack_d,d+3,ack_n);
                pthread_cond_broadcast(&cv);
            }
            pthread_mutex_unlock(&mu);
        }
        break;
    case 9: if(n>=26&&d[0]){ struct key k; memcpy(&k,d+1,sizeof k); pthread_mutex_lock(&mu); int i=0; while(i<nk&&memcmp(keys[i].ba,k.ba,6)) i++; if(i<nk) memmove(keys+i,keys+i+1,(--nk-i)*sizeof*keys); if(nk==32) memmove(keys,keys+1,(--nk)*sizeof*keys); keys[nk++]=k; keys_save(); struct dev*v=dv_get(k.ba,1); if(v){ v->paired=1; devs_save(); chg(); } pthread_mutex_unlock(&mu); say("已配对 %s\n",ba_s(k.ba)); } break;      /* new link key */
    case 0xb: if(n>=13){ char nm[100]; int l=d[11]|d[12]<<8; name_of(d+13,l<n-13?l:n-13,nm,100); u32 c=cls_of(d+13,l<n-13?l:n-13); pthread_mutex_lock(&mu); struct dev*v=dv_get(d,1); if(v){ struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); v->conn=1; v->tries=0; v->tc=ts.tv_sec; int w=0; if(c&&c!=v->cls) v->cls=c,w=1; if(*nm&&strcmp(nm,v->name)) snprintf(v->name,80,"%.79s",nm),w=1; if(w&&v->paired) devs_save(); chg(); } pthread_mutex_unlock(&mu); say("蓝牙已连接 %s %s\n",ba_s(d),nm); } break;
    case 0x12: if(n>=14){ char nm[100]; int l=d[12]|d[13]<<8; if(l>n-14) l=n-14; name_of(d+14,l,nm,100); u32 fl=d[8]|d[9]<<8|d[10]<<16|(u32)d[11]<<24,c=cls_of(d+14,l); pthread_mutex_lock(&mu); struct dev*v=dv_get(d,1); if(v){ v->seen=1; if(c) v->cls=c; int w=*nm&&strcmp(nm,v->name); if(w){ snprintf(v->name,80,"%.79s",nm); if(v->paired) devs_save(); } } int kn=v&&*v->name; pthread_mutex_unlock(&mu); if(fl&1){ u8 q[8]; memcpy(q,d,7); q[7]=kn; put(0x25,q,8); } chg(); } break;      /* found; the kernel asks whether it shall find out the name */
    case 0x13: if(n>=2){ mg_scan_on=d[1]; chg(); } break;
    case 0xc:
        if(n>=7){
            link_down(d);
            say("蓝牙已断开 %s（%d）\n",ba_s(d),n>7?d[7]:-1);
        }
        break;
    case 0xe: if(n>=8){ u8 r[24]={0}; memcpy(r,d,7); r[7]=4; memcpy(r+8,"0000",4); put(0x16,r,24); } break;      /* an old device asks for a PIN */
    case 0xf: if(n>=7){ put(0x1c,d,7); if(n>=12&&!d[7]) say("配对码 %06u\n",d[8]|d[9]<<8|d[10]<<16|(u32)d[11]<<24); } break;      /* the numbers are the same: yes */
    case 0x11: if(n>=8) say("配对失败 %s（%d）\n",ba_s(d),d[7]); break; } } }
int mg_init(int index,const char*name,const char*dir){ ix=index; snprintf(dir_,64,"%s",dir); keys_load(); ms=socket(AF_BT,SOCK_RAW|SOCK_CLOEXEC,1); struct hci a={AF_BT,0xffff,3}; if(ms<0||bind(ms,(void*)&a,6)<0){ say("内核没有蓝牙管理接口：%s\n",strerror(errno)); return -1; } pthread_t t; pthread_create(&t,0,rd,0); pthread_detach(t);
    if(cmd(4,0,0)||ack_n<20){ say("没有蓝牙适配器 hci%d\n",ix); return -1; } memcpy(my_ba,ack_d,6); u32 cur=ack_d[13]|ack_d[14]<<8|ack_d[15]<<16;
    keys_import(); devs_load(); /* The kernel tells that the module is off a moment before it is: switched on in between, it never answers. So wait until it says so itself */
    if(cur&1){ cmd1(5,0); for(int i=0;i<30&&!cmd(4,0,0)&&ack_n>=17&&(ack_d[13]&1);i++) usleep(100000); usleep(300000); } if(!(cur&0x80)&&ack_n) cmd1(0x2a,1); cmd1(0xb,1); { u8 io=3; cmd(0x18,&io,1); }
    { u8 k[3+32*sizeof(struct key)]={0,nk,0}; memcpy(k+3,keys,nk*sizeof*keys); cmd(0x12,k,3+nk*sizeof*keys); }
    { u8 n[249+11]={0}; snprintf((char*)n,248,"%s",name); snprintf((char*)n+249,11,"%s",name); cmd(0xf,n,260); } { u8 c[2]={4,0x14}; cmd(0xe,c,2); }
    static const u16 uu[]={0x110b,0x110c,0x110e,0x110a}; for(int i=0;i<4;i++){ u8 u[17]={0xfb,0x34,0x9b,0x5f,0x80,0,0,0x80,0,0x10,0,0,uu[i],uu[i]>>8,0,0,i?0:0x24}; cmd(0x10,u,17); }      /* service bits: audio, rendering */
    cmd1(9,1); { int e=0,i=0; wait_=8; while((e=cmd1(5,1))&&++i<4){ if(e<0&&!cmd(4,0,0)&&ack_n>=17&&(ack_d[13]&1)){ e=0; break; } usleep(400000); } wait_=6; if(i) say("打开蓝牙：第 %d 次，结果 %d\n",i+1,e); if(e){ say("无法打开蓝牙\n"); return -1; } } cmd1(7,1); { u8 d[3]={1,0,0}; cmd(6,d,3); } return 0; }
void mg_scan(int on){ u8 t=1; if(on){ pthread_mutex_lock(&mu); for(int i=nd-1;i>=0;i--) if(!dv[i].paired&&!dv[i].conn) memmove(dv+i,dv+i+1,(--nd-i)*sizeof*dv); else dv[i].seen=0; pthread_mutex_unlock(&mu); chg(); put(0x23,&t,1); } else if(mg_scan_on) put(0x24,&t,1); }
void mg_unpair(const u8*ba){ u8 b[8]={0}; memcpy(b,ba,6); b[7]=1; put(0x1b,b,8); pthread_mutex_lock(&mu); int i=0; while(i<nk&&memcmp(keys[i].ba,ba,6)) i++; if(i<nk){ memmove(keys+i,keys+i+1,(--nk-i)*sizeof*keys); keys_save(); } struct dev*d=dv_get(ba,0); if(d){ d->paired=0; d->busy=0; devs_save(); } pthread_mutex_unlock(&mu); chg(); }
void mg_name(const char*name){ u8 n[249+11]={0}; snprintf((char*)n,248,"%s",name); snprintf((char*)n+249,11,"%s",name); put(0xf,n,260); }
void mg_drop(const u8*ba){ u8 b[7]={0}; memcpy(b,ba,6); put(MG_DISCONNECT,b,7); }
void mg_down(void){ if(ms<0) return; u8 d[3]={0,0,0}; cmd(6,d,3); cmd1(5,0); }
int l2_listen(int psm,int imtu){ int f=socket(AF_BT,SOCK_SEQPACKET|SOCK_CLOEXEC,0); struct l2 a={AF_BT,psm}; memcpy(a.ba,my_ba,6); if(f<0||bind(f,(void*)&a,14)<0){ say("端口 %d：%s（旧的蓝牙服务还在运行？）\n",psm,strerror(errno)); if(f>=0) close(f); return -1; } if(imtu){ struct{ u16 om,im,fl; u8 mode,fcs,tx; u16 win; }o; socklen_t l=sizeof o; if(!getsockopt(f,6,1,&o,&l)){ o.im=imtu; setsockopt(f,6,1,&o,l); } } if(psm!=1){ u8 sec[2]={2,0}; setsockopt(f,274,4,sec,2); } listen(f,4); return f; }
