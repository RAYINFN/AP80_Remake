#include "ap.h"
#include <libavutil/mem.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include "../ldac/ldacdec.h"
#undef min
#undef max
const char*const cname[C_N]={"SBC","AAC","aptX","aptX HD","LDAC"};
int ldacDecode_type(ldacdec_t*,uint8_t*,void*,int*,LDACBT_SMPL_FMT_T); static ldacdec_t ld;
static AVCodecContext*cx; static AVPacket*pk; static AVFrame*fr; static int cur=-1;
void bdec_close(void){ avcodec_free_context(&cx); av_packet_free(&pk); av_frame_free(&fr); cur=-1; }
/* AAC comes packed as LATM. Not every phone sends the description of the stream along (or only with the first packet): what is missing is made of what was agreed on */
static struct{ const u8*p; int n,at; } B; static u32 gb(int k){ u32 v=0; while(k--){ int b=B.at>>3; v=v<<1|(b<B.n?B.p[b]>>(7-(B.at&7))&1:0); B.at++; } return v; } static u32 gv(void){ int k=gb(2)+1; u32 v=0; while(k--) v=v<<8|gb(8); return v; }
static struct{ int rate,open,sub,flt,ver,other,have,need; u32 olen; u8 asc[16]; int ascn; u8 part[8192]; int pn; } LT;
static int freq(void){ static const int f[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350}; int i=gb(4); return i==15?(int)gb(24):i<13?f[i]:0; }
/* AudioSpecificConfig: walks over it, so that its length is known */
static int asc(void){ int a=B.at,t=gb(5); if(t==31) t=32+gb(6); int r=freq(); gb(4); int e=t; if(t==5||t==29){ freq(); e=gb(5); } if(e!=2&&e!=1&&e!=4) return -1; gb(1); if(gb(1)) gb(14); int x=gb(1); if(x) return -1; if(!r) return -1; int n=B.at-a,z=B.at; B.at=a; memset(LT.asc,0,sizeof LT.asc); if(n>100) return -1; for(int i=0;i<n;i++) if(gb(1)) LT.asc[i>>3]|=128>>(i&7); LT.ascn=(n+7)/8; B.at=z; LT.have=1; return n; }
static int muxcfg(void){ LT.ver=gb(1); if(LT.ver&&gb(1)) return -1; if(LT.ver) gv(); gb(1); LT.sub=gb(6); if(gb(4)||gb(3)) return -1; u8 o[16]; memcpy(o,LT.asc,16); int h=LT.have; if(LT.ver){ int l=gv(),n=asc(); if(n<0) return -1; B.at+=l-n>0?l-n:0; } else if(asc()<0) return -1; if(!h||memcmp(o,LT.asc,16)) LT.need=1; LT.flt=gb(3); if(LT.flt==0) gb(8); else return -1; LT.other=gb(1); LT.olen=0; if(LT.other){ if(LT.ver) LT.olen=gv(); else { int e; do{ e=gb(1); LT.olen=LT.olen<<8|gb(8); }while(e); } } if(gb(1)) gb(8); return 0; }
static int aac_open(void); static int feed(const u8*p,int n,int32_t*o,int max); static void hexs(const char*w,const u8*p,int n){ static int k; if(k++>5) return; char b[200]; int m=0; for(int i=0;i<n&&i<40;i++) m+=snprintf(b+m,200-m,"%02x ",p[i]); say("%s（%d 字节）：%s\n",w,n,b); }
u32 bdec_ts; static int latm(const u8*p,int n,int32_t*o,int max){ static u32 ts; if(bdec_ts!=ts){ ts=bdec_ts; LT.pn=0; }      /* a frame may come in several packets with the same time; not every phone marks the last one */
     if(LT.pn){ if(LT.pn+n>(int)sizeof LT.part){ LT.pn=0; return -1; } memcpy(LT.part+LT.pn,p,n); LT.pn+=n; p=LT.part; n=LT.pn; } B.p=p; B.n=n; B.at=0; if(!gb(1)&&muxcfg()<0){ hexs("AAC：看不懂的流描述",p,n); LT.pn=0; return -1; }
    if(!LT.have){ static const int f[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350}; int i=0; while(i<12&&f[i]!=LT.rate) i++; LT.asc[0]=2<<3|i>>1; LT.asc[1]=(i&1)<<7|2<<3; LT.ascn=2; LT.have=LT.need=1; LT.sub=0; hexs("AAC：手机没有发送流描述，按协商结果解码",p,n); }
    int g=0; for(int s=0;s<=LT.sub;s++){ int l=0,b; do{ b=gb(8); l+=b; }while(b==255&&B.at<8*n); if(!l) continue; if(B.at+8*l>8*n){ if(n>6000||s){ LT.pn=0; hexs("AAC：长度不对",p,n); return g?g:-1; } if(p!=LT.part) memcpy(LT.part,p,n); LT.pn=n; return g; }      /* the rest comes with the next packet */
        static u8 f[8192]; int sh=B.at&7,q=B.at>>3; for(int i=0;i<l;i++) f[i]=sh?p[q+i]<<sh|(q+i+1<n?p[q+i+1]>>(8-sh):0):p[q+i]; B.at+=8*l; if(LT.need){ LT.need=0; if(aac_open()<0) return -1; } int r=feed(f,l,o+2*g,max-g); if(r<0){ hexs("AAC：解码出错",p,n); LT.pn=0; return g?g:-1; } g+=r; } LT.pn=0; return g; }
static int aac_open(void){ avcodec_free_context(&cx); const AVCodec*k=avcodec_find_decoder(AV_CODEC_ID_AAC); if(!k||!(cx=avcodec_alloc_context3(k))) return -1; cx->sample_rate=LT.rate; av_channel_layout_default(&cx->ch_layout,2); cx->thread_count=1; cx->extradata=av_mallocz(LT.ascn+64); if(!cx->extradata) return -1; memcpy(cx->extradata,LT.asc,LT.ascn); cx->extradata_size=LT.ascn; return avcodec_open2(cx,k,0); }
int bdec_open(int c,int rate){ bdec_close(); if(c==C_AAC){ memset(&LT,0,sizeof LT); LT.rate=rate; pk=av_packet_alloc(); fr=av_frame_alloc(); if(!pk||!fr) return -1; cur=c; return 0; } if(c==C_LDAC){ memset(&ld,0,sizeof ld); ldacdecInit(&ld); cur=c; return 0; }
    static const int id[C_N]={AV_CODEC_ID_SBC,AV_CODEC_ID_AAC_LATM,AV_CODEC_ID_APTX,AV_CODEC_ID_APTX_HD,0}; const AVCodec*k=avcodec_find_decoder(id[c]); if(!k) return -1; cx=avcodec_alloc_context3(k); pk=av_packet_alloc(); fr=av_frame_alloc(); if(!cx||!pk||!fr) return -1; cx->sample_rate=rate; av_channel_layout_default(&cx->ch_layout,2); cx->thread_count=1; if(avcodec_open2(cx,k,0)<0){ bdec_close(); return -1; } cur=c; return 0; }
static int32_t q24(float v){ v*=8388608.f; return v>=8388607.f?8388607:v<=-8388608.f?-8388608:f2i(v); }
static int feed(const u8*p,int n,int32_t*o,int max){
    /* SBC may carry several frames per packet. Reuse only unshared storage,
     * retaining FFmpeg's zero padding even when the next frame is shorter. */
    if(n<=0) return -1;
    if(!pk->buf||!av_buffer_is_writable(pk->buf)){
        av_packet_unref(pk);
        if(av_new_packet(pk,n)<0) return -1;
    } else if(n>pk->size){
        if(av_grow_packet(pk,n-pk->size)<0) return -1;
    } else if(n<pk->size) av_shrink_packet(pk,n);
    memcpy(pk->data,p,n);
    if(avcodec_send_packet(cx,pk)<0) return -1;
    int g=0; while(avcodec_receive_frame(cx,fr)>=0){ int m=fr->nb_samples,ch=fr->ch_layout.nb_channels; if(m>max-g) m=max-g; void*a=fr->extended_data[0],*b=ch>1?fr->extended_data[1]:a; switch(fr->format){
        case AV_SAMPLE_FMT_S16P: for(int i=0;i<m;i++){ o[2*(g+i)]=((int16_t*)a)[i]*256; o[2*(g+i)+1]=((int16_t*)b)[i]*256; } break;
        case AV_SAMPLE_FMT_S32P: for(int i=0;i<m;i++){ o[2*(g+i)]=((int32_t*)a)[i]>>8; o[2*(g+i)+1]=((int32_t*)b)[i]>>8; } break;
        case AV_SAMPLE_FMT_FLTP: for(int i=0;i<m;i++){ o[2*(g+i)]=q24(((float*)a)[i]); o[2*(g+i)+1]=q24(((float*)b)[i]); } break; default: m=0; } g+=m; av_frame_unref(fr); } return g; }
static int sbc_len(const u8*b,int n){ if(n<4||b[0]!=0x9c) return -1; int bl=4*((b[1]>>4&3)+1),mode=b[1]>>2&3,sb=b[1]&1?8:4,bp=b[2],ch=mode?2:1; return 4+(4*sb*ch)/8+((mode<2?bl*ch*bp:(mode==3?sb:0)+bl*bp)+7)/8; }
int bdec(const u8*p,int n,int32_t*o,int max){ int g=0,r; switch(cur){
    case C_SBC: if(n<2||(p[0]&0x80)) return -1; for(int k=p[0]&15,q=1;k>0&&q<n;k--){ int l=sbc_len(p+q,n-q); if(l<0||l>n-q) return g?g:-1; if((r=feed(p+q,l,o+2*g,max-g))<0) return g?g:-1; g+=r; q+=l; } return g;
    case C_AAC: return n<1||n>8000?-1:latm(p,n,o,max);
    case C_APTX: return feed(p,n-n%4,o,max); case C_APTXHD: return feed(p,n-n%6,o,max);
    case C_LDAC:{ static u8 b[4096]; if(n<4||n>1500) return -1; int fr_=p[0]&15; memcpy(b,p+1,n-1); memset(b+n-1,0,1024); for(int q=0;fr_>0&&q<n-1;fr_--){ int u=0; if(max-g<256||ldacDecode_24(&ld,b+q,o+2*g,&u)<0||u<=0||u>n-1-q) return g?g:-1; int m=ld.frame.frameSamples; if(ld.frame.channelCount!=2) return g?g:-1; g+=m; q+=u; } return g; } } return -1; }
