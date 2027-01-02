/* Every music format through FFmpeg's libraries: stereo, 24 bits in the low part of an int. Samples are only changed where they have to be: DSD becomes PCM, and a rate that the
 * sound chip does not have is converted. */
#include "ap80play.h"
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
/* half and double rates (DSD, 352.8 and 384 kHz, 24 kHz): a half band filter of 63 taps, half of them zero. Much cheaper than a general converter */
#define HB 16
#define HL (2*HB)
struct hb{ float h[2][HL+2+8192]; int n; }; static float hk[HB]; static void hb_init(void){ if(hk[0]) return; double s=0,w[HB]; for(int k=0;k<HB;k++){ int m=2*k+1; double x=m/(2.*HB),b=8*sqrt(1-x*x),a=1,t=1,a0=1,t0=1; for(int i=1;i<30;i++){ t*=b*b/4/(i*i); a+=t; t0*=16./(i*i); a0+=t0; } w[k]=(k&1?-1:1)/(M_PI*m)*a/a0; s+=2*w[k]; } for(int k=0;k<HB;k++) hk[k]=w[k]*.5/s; }
static int hb_down(struct hb*b,float**x,int n){ int m=0; for(int c=0;c<2;c++) memcpy(b->h[c]+b->n,x[c],n*4); int e=b->n+n,i=0; for(;i+2*HL-1<=e;i+=2,m++) for(int c=0;c<2;c++){ const float*p=b->h[c]+i+HL-1; float v=.5f*p[0]; for(int k=0;k<HB;k++) v+=hk[k]*(p[-(2*k+1)]+p[2*k+1]); x[c][m]=v; } b->n=e-i; for(int c=0;c<2;c++) memmove(b->h[c],b->h[c]+i,b->n*4); return m; }
static int hb_up(struct hb*b,float**x,int n,float**o){ int m=0; for(int c=0;c<2;c++) memcpy(b->h[c]+b->n,x[c],n*4); int e=b->n+n,i=0; for(;i+HL<=e;i++,m+=2) for(int c=0;c<2;c++){ const float*p=b->h[c]+i+HB-1; float v=0; for(int k=0;k<HB;k++) v+=hk[k]*(p[-k]+p[k+1]); o[c][m]=p[0]; o[c][m+1]=2*v; } b->n=e-i; for(int c=0;c<2;c++) memmove(b->h[c],b->h[c]+i,b->n*4); return m; }
/* DSD: one bit samples straight to 176.4 or 192 kHz. A filter of 192 taps (384, 768 for the double rates), flat to 22 kHz, taken from tables a byte at a time; both halves of the symmetric filter share a table */
struct dsd{ int half,step,lsb,planar,n; float(*t)[256]; u8*h[2],*b[2]; }; static u8 rv[256];
#define DSN 16384
static void dsd_del(struct dsd*z){ if(!z) return; free(z->t); for(int c=0;c<2;c++){ free(z->h[c]); free(z->b[c]); } free(z); }
static void dsd_zero(struct dsd*z){ z->n=2*z->half-1; for(int c=0;c<2;c++) for(int i=0;i<z->n;i++){ z->h[c][i]=0x69; z->b[c][i]=rv[0x69]; } }
static struct dsd*dsd_new(int step,int lsb,int planar){ struct dsd*z=calloc(1,sizeof*z); if(!z) return 0; int nb=12*step,N=8*nb; z->half=nb/2; z->step=step; z->lsb=lsb; z->planar=planar; z->t=malloc(z->half*sizeof*z->t); int ok=z->t!=0; for(int c=0;c<2;c++){ z->h[c]=malloc(DSN+nb); z->b[c]=malloc(DSN+nb); ok=ok&&z->h[c]&&z->b[c]; } double*w=malloc(N*sizeof*w); if(!ok||!w){ free(w); dsd_del(z); return 0; }
    double sum=0,fc=70./(1411.2*step),bt=10.5,a0=1,t0=1; for(int i=1;i<40;i++){ t0*=bt*bt/4/(i*i); a0+=t0; } for(int i=0;i<N;i++){ double m=i-(N-1)/2.,x=2*m/N,y=bt*sqrt(1-x*x),a=1,t=1; for(int k=1;k<40;k++){ t*=y*y/4/(k*k); a+=t; } sum+=w[i]=sin(M_PI*fc*m)/(M_PI*m)*a/a0; } for(int j=0;j<z->half;j++) for(int b=0;b<256;b++){ double v=0; for(int i=0;i<8;i++) v+=w[8*j+i]/sum*(b>>(lsb?i:7-i)&1?1:-1); z->t[j][b]=v; } free(w); for(int i=0;i<256;i++){ int q=0; for(int k=0;k<8;k++) if(i>>k&1) q|=128>>k; rv[i]=q; } dsd_zero(z); return z; }
struct dec{ struct decinfo i; struct dsd*ds; int ns; struct hb*b[4]; AVFormatContext*f; AVCodecContext*c; AVPacket*p; AVFrame*r; SwrContext*sw; int st,off,end,whole,src,skipb; struct md5 m; u8 sum[16]; int has; i64 skip,left; char kind[24]; int32_t*o; int on,oc,oh; };
void dec_close(struct dec*d){ if(!d) return; swr_free(&d->sw); dsd_del(d->ds); for(int i=0;i<4;i++) free(d->b[i]); av_frame_free(&d->r); av_packet_free(&d->p); avcodec_free_context(&d->c); avformat_close_input(&d->f); free(d->o); free(d); }
static int chip(int r){ static const int k[]={8000,11025,16000,22050,32000,44100,48000,88200,96000,176400,192000}; for(int i=0;i<11;i++) if(k[i]==r) return r; if(r%44100==0) return r>176400?176400:r; if(r>192000) return 192000; return r%11025==0?44100:48000; }
struct dec*dec_open(const char*path,const char**err){ char u[1200]; static int q; if(!q){ q=1; av_log_set_level(AV_LOG_QUIET); } snprintf(u,sizeof u,"file:%s",path); *err="无法打开，格式不支持或文件损坏"; struct dec*d=calloc(1,sizeof*d); if(!d) return 0; AVDictionary*o=0; av_dict_set(&o,"probesize","1000000",0); int e=avformat_open_input(&d->f,u,0,&o); av_dict_free(&o); if(e<0) goto bad;
    d->f->max_analyze_duration=AV_TIME_BASE; for(unsigned i=0;i<d->f->nb_streams;i++) if(d->f->streams[i]->codecpar->codec_type!=AVMEDIA_TYPE_AUDIO) d->f->streams[i]->discard=AVDISCARD_ALL; if(avformat_find_stream_info(d->f,0)<0) goto bad; const AVCodec*k=0; if((d->st=av_find_best_stream(d->f,AVMEDIA_TYPE_AUDIO,-1,-1,&k,0))<0||!k) goto bad;
    AVStream*s=d->f->streams[d->st]; d->c=avcodec_alloc_context3(k); d->p=av_packet_alloc(); d->r=av_frame_alloc(); if(!d->c||!d->p||!d->r||avcodec_parameters_to_context(d->c,s->codecpar)<0) goto bad; d->c->pkt_timebase=s->time_base; d->c->thread_count=1; if(avcodec_open2(d->c,k,0)<0) goto bad;
    AVCodecParameters*a=s->codecpar; int dsd=!strncmp(k->name,"dsd",3); d->src=a->sample_rate; if(d->src<1||a->ch_layout.nb_channels<1||a->ch_layout.nb_channels>8){ *err="声道数或采样率不正确"; goto bad; }
    for(int i=0;i<(int)sizeof d->kind-1&&k->name[i]&&k->name[i]!='_';i++) d->kind[i]=k->name[i]>='a'&&k->name[i]<='z'?k->name[i]-32:k->name[i]; if(!strncmp(k->name,"pcm",3)) strcpy(d->kind,"PCM"); if(!strncmp(k->name,"wmav",4)) strcpy(d->kind,"WMA"); if(!strncmp(k->name,"mp3",3)) strcpy(d->kind,"MP3"); if(dsd) sprintf(d->kind,"DSD%d",d->src*8/44100);
    { int x=d->src,n=0,o_=chip(x); while(x>o_&&!(x&1)&&n<4) x>>=1,n++; if(x!=o_){ x=d->src; n=0; while(x<o_&&n>-4) x<<=1,n--; } if(x==o_&&n){ hb_init(); d->ns=n; for(int i=0;i<abs(n);i++) if(!(d->b[i]=calloc(1,sizeof(struct hb)))) goto bad; } }
    if(dsd&&a->ch_layout.nb_channels<=2&&d->src%chip(d->src)==0&&d->src/chip(d->src)>1){ int id=a->codec_id; if(!(d->ds=dsd_new(d->src/chip(d->src),id==AV_CODEC_ID_DSD_LSBF||id==AV_CODEC_ID_DSD_LSBF_PLANAR,id==AV_CODEC_ID_DSD_LSBF_PLANAR||id==AV_CODEC_ID_DSD_MSBF_PLANAR))) goto bad; }
    int bits=a->bits_per_raw_sample?a->bits_per_raw_sample:a->bits_per_coded_sample; if(dsd) bits=1; else if(bits<8||bits>64) bits=16; double sec=s->duration>0?s->duration*av_q2d(s->time_base):d->f->duration>0?d->f->duration/(double)AV_TIME_BASE:0; int out=chip(d->src); d->i=(struct decinfo){d->kind,out,a->ch_layout.nb_channels,bits,(i64)(sec*out+.5),dsd?d->src*8:d->src,d->f->duration_estimation_method!=AVFMT_DURATION_FROM_BITRATE};
    if(!strcmp(k->name,"flac")&&a->extradata_size>=34){ static const u8 z[16]; memcpy(d->sum,a->extradata+18,16); d->has=memcmp(d->sum,z,16)!=0&&out==d->src; } md5_init(&d->m); d->whole=1; return d;
bad: dec_close(d); return 0; }
const struct decinfo*dec_info(struct dec*d){ return &d->i; }
static int grow(struct dec*d,int n){ if(d->on+n<=d->oc) return 0; if(d->oh){ memmove(d->o,d->o+2*d->oh,(size_t)(d->on-d->oh)*8); d->on-=d->oh; d->oh=0; if(d->on+n<=d->oc) return 0; } int c=d->on+n+4096; int32_t*p=realloc(d->o,(size_t)c*8); if(!p) return -1; d->o=p; d->oc=c; return 0; }
static void sums(struct dec*d,AVFrame*r){ static u8 b[4096*4]; int by=(d->i.bits+7)/8,k=0,ch=r->ch_layout.nb_channels,pl=av_sample_fmt_is_planar(r->format),w=av_get_bytes_per_sample(r->format),sh=w*8-d->i.bits; for(int i=0;i<r->nb_samples;i++) for(int c=0;c<ch;c++){ const u8*p=pl?r->extended_data[c]+i*w:r->extended_data[0]+(i*ch+c)*w; int32_t v=w==2?*(int16_t*)p:*(int32_t*)p; v>>=sh; for(int j=0;j<by;j++) b[k++]=(u32)v>>(8*j); if(k>(int)sizeof b-4){ md5_add(&d->m,b,k); k=0; } } md5_add(&d->m,b,k); }
static int32_t f24(double v){ v*=8388608.; return v>=8388607.?8388607:v<=-8388608.?-8388608:(int32_t)lrint(v); }
static int32_t at(AVFrame*r,int c,int i){ int ch=r->ch_layout.nb_channels,pl=av_sample_fmt_is_planar(r->format); const void*b=pl?r->extended_data[c]:r->extended_data[0]; int k=pl?i:i*ch+c; switch(av_get_packed_sample_fmt(r->format)){ case AV_SAMPLE_FMT_U8: return (((const u8*)b)[k]-128)*65536; case AV_SAMPLE_FMT_S16: return ((const int16_t*)b)[k]*256; case AV_SAMPLE_FMT_S32: return ((const int32_t*)b)[k]>>8; case AV_SAMPLE_FMT_FLT: return f24(((const float*)b)[k]); case AV_SAMPLE_FMT_DBL: return f24(((const double*)b)[k]); default: return 0; } }
static int dsd_take(struct dec*d,const AVPacket*p){ struct dsd*z=d->ds; int ch=d->i.ch,n=p->size/ch; for(int q=0;q<n;){ int m=n-q<DSN?n-q:DSN; for(int c=0;c<2;c++){ int k=ch>1?c:0; const u8*s=z->planar?p->data+k*n+q:p->data+q*ch+k; int st=z->planar?1:ch; u8*h=z->h[c]+z->n,*b=z->b[c]+z->n; for(int i=0;i<m;i++,s+=st){ h[i]=*s; b[i]=rv[*s]; } } q+=m; int e=z->n+m,nb=2*z->half,o=e>=nb?(e-nb)/z->step+1:0; if(grow(d,o)) return -1; for(int c=0;c<2;c++){ int32_t*w=d->o+2*d->on+c; const u8*h=z->h[c],*b=z->b[c]+nb-1; for(int i=0;i<o;i++,h+=z->step,b+=z->step,w+=2){ float v=0; for(int j=0;j<z->half;j++) v+=z->t[j][h[j]]+z->t[j][b[-j]]; *w=f24(v); } } d->on+=o; z->n=e-o*z->step; for(int c=0;c<2;c++){ memmove(z->h[c],z->h[c]+o*z->step,z->n); memmove(z->b[c],z->b[c]+o*z->step,z->n); } } return 0; }
/* FFmpeg decodes ALAC as planar signed integers. Convert one frame at
 * a time to the DAC's interleaved 24-bit range, without per-sample format
 * lookups or floating point. Mono uses the same plane for both channels. */
static void stereo24(AVFrame *r,int32_t *out){
    int right=r->ch_layout.nb_channels>1;
    if(r->format==AV_SAMPLE_FMT_S16P){
        const int16_t *l=(const int16_t *)r->extended_data[0];
        const int16_t *rr=(const int16_t *)r->extended_data[right];
        for(int i=0;i<r->nb_samples;i++){
            out[2*i]=l[i]*256;
            out[2*i+1]=rr[i]*256;
        }
    }else if(r->format==AV_SAMPLE_FMT_S32P){
        const int32_t *l=(const int32_t *)r->extended_data[0];
        const int32_t *rr=(const int32_t *)r->extended_data[right];
        for(int i=0;i<r->nb_samples;i++){
            out[2*i]=l[i]>>8;
            out[2*i+1]=rr[i]>>8;
        }
    }else{
        for(int i=0;i<r->nb_samples;i++){
            out[2*i]=at(r,0,i);
            out[2*i+1]=right?at(r,1,i):out[2*i];
        }
    }
}

static int take(struct dec*d,AVFrame*r){
    int n=r->nb_samples,ch=r->ch_layout.nb_channels;
    if(d->src==d->i.rate && r->sample_rate==d->src && ch<=2){
        if(grow(d,n)) return -1;
        stereo24(r,d->o+2*d->on);
        d->on+=n;
        return 0;
    }
    if(d->ns&&r->sample_rate==d->src){ static float x[2][8192],y[2][8192]; for(int q=0;q<n;){ int lim=d->ns>0?2048:512,m=n-q<lim?n-q:lim; if(r->format==AV_SAMPLE_FMT_FLTP){ memcpy(x[0],(float*)r->extended_data[0]+q,m*4); memcpy(x[1],(float*)r->extended_data[ch>1]+q,m*4); } else for(int i=0;i<m;i++){ x[0][i]=at(r,0,q+i)/8388608.f; x[1][i]=ch>1?at(r,1,q+i)/8388608.f:x[0][i]; } q+=m; float*a[2]={x[0],x[1]},*b[2]={y[0],y[1]}; for(int i=0;i<abs(d->ns);i++) if(d->ns>0) m=hb_down(d->b[i],a,m); else { m=hb_up(d->b[i],a,m,b); float*t0=a[0],*t1=a[1]; a[0]=b[0]; a[1]=b[1]; b[0]=t0; b[1]=t1; } if(grow(d,m)) return -1; int32_t*o=d->o+2*d->on; for(int i=0;i<m;i++){ o[2*i]=f24(a[0][i]); o[2*i+1]=f24(a[1][i]); } d->on+=m; } return 0; }
    if(!d->sw){ AVChannelLayout s=AV_CHANNEL_LAYOUT_STEREO; if(swr_alloc_set_opts2(&d->sw,&s,AV_SAMPLE_FMT_S32,d->i.rate,&r->ch_layout,r->format,r->sample_rate,0,0)<0) return -1; av_opt_set_int(d->sw,"filter_size",64,0); av_opt_set_double(d->sw,"cutoff",d->i.kind[0]=='D'?.55:.95,0); if(swr_init(d->sw)<0) return -1; } int m=swr_get_out_samples(d->sw,n)+16; if(grow(d,m)) return -1; u8*o=(u8*)(d->o+2*d->on); m=swr_convert(d->sw,&o,m,(const u8**)r->extended_data,n); if(m<0) return -1; int32_t*q=(int32_t*)o; for(int i=0;i<2*m;i++) q[i]>>=8; d->on+=m; return 0; }
int dec_read(struct dec*d,int32_t*o,int n,int check){ while(d->on-d->oh<n&&!d->end){ if(d->ds){ int e=av_read_frame(d->f,d->p); if(e<0){ d->end=1; break; } if(d->p->stream_index==d->st) e=dsd_take(d,d->p); av_packet_unref(d->p); if(e<0) d->end=1; continue; } int r=avcodec_receive_frame(d->c,d->r); if(r==AVERROR(EAGAIN)){ r=av_read_frame(d->f,d->p); if(r<0){ avcodec_send_packet(d->c,0); continue; } if(d->p->stream_index==d->st&&avcodec_send_packet(d->c,d->p)<0) d->whole=0; av_packet_unref(d->p); continue; } if(r<0){ if(r!=AVERROR_EOF&&++d->skipb<50){ d->whole=0; continue; } d->end=1; if(d->sw){ if(!grow(d,8192)){ u8*q=(u8*)(d->o+2*d->on); int m=swr_convert(d->sw,&q,8192,0,0); for(int i=0;i<2*m;i++) ((int32_t*)q)[i]>>=8; if(m>0) d->on+=m; } } break; } if(check&&d->has) sums(d,d->r); int e=take(d,d->r); av_frame_unref(d->r); if(e<0){ d->end=1; break; } }
    int g=d->on-d->oh; if(g>n) g=n; memcpy(o,d->o+2*d->oh,(size_t)g*8); d->oh+=g; if(d->oh==d->on) d->oh=d->on=0; return g; }
int dec_seek(struct dec*d,i64 fr){ AVStream*s=d->f->streams[d->st]; double t=(double)fr/d->i.rate; if(t<0) t=0; i64 ts=(i64)(t/av_q2d(s->time_base))+(s->start_time!=AV_NOPTS_VALUE?s->start_time:0); if(av_seek_frame(d->f,d->st,ts,AVSEEK_FLAG_BACKWARD)<0&&avformat_seek_file(d->f,d->st,INT64_MIN,ts,INT64_MAX,0)<0) return -1; avcodec_flush_buffers(d->c); swr_free(&d->sw); if(d->ds) dsd_zero(d->ds); for(int i=0;i<4;i++) if(d->b[i]) d->b[i]->n=0; d->on=d->oh=d->end=0; d->whole=0;
    /* from the frame before to the exact place */
    for(int k=0;k<400;k++){ if(d->ds){ if(av_read_frame(d->f,d->p)<0) return 0; int e=0,go=0; if(d->p->stream_index==d->st){ i64 pt=d->p->pts; double a=pt==AV_NOPTS_VALUE?t:(pt-(s->start_time!=AV_NOPTS_VALUE?s->start_time:0))*av_q2d(s->time_base),z=a+(double)(d->p->size/d->i.ch)/d->src; if(z>t){ go=1; e=dsd_take(d,d->p); int c=(int)((t-a)*d->i.rate+.5); if(c>0){ d->oh+=c; if(d->oh>d->on) d->oh=d->on; } } } av_packet_unref(d->p); if(e<0) return -1; if(go) return 0; continue; } int r=avcodec_receive_frame(d->c,d->r); if(r==AVERROR(EAGAIN)){ r=av_read_frame(d->f,d->p); if(r<0) return 0; if(d->p->stream_index==d->st) avcodec_send_packet(d->c,d->p); av_packet_unref(d->p); continue; } if(r==AVERROR_EOF) return 0; if(r<0) continue; i64 pt=d->r->best_effort_timestamp; double a=pt==AV_NOPTS_VALUE?t:(pt-(s->start_time!=AV_NOPTS_VALUE?s->start_time:0))*av_q2d(s->time_base),z=a+(double)d->r->nb_samples/d->r->sample_rate; if(z>t){ int e=take(d,d->r); av_frame_unref(d->r); if(e<0) return -1; int c=(int)((t-a)*d->i.rate+.5); if(c>0){ d->oh+=c; if(d->oh>d->on) d->oh=d->on; } return 0; } av_frame_unref(d->r); } return 0; }
int dec_ok(struct dec*d){ u8 r[16]; if(!d->has) return d->whole?-1:0; if(!d->whole) return 0; md5_end(&d->m,r); return !memcmp(r,d->sum,16); }
const char*dec_tag(struct dec*d,const char*k){ AVDictionaryEntry*e=av_dict_get(d->f->metadata,k,0,0); if(!e) e=av_dict_get(d->f->streams[d->st]->metadata,k,0,0); return e?e->value:""; }
/* what the interface wants to know besides: bit rate, ReplayGain in dB (mode 1: track, 2: album; 0 when there is none), words that lie in the file */
int dec_br(struct dec*d){ i64 b=d->f->bit_rate; if(b<=0) b=d->f->streams[d->st]->codecpar->bit_rate; return b>0?(int)(b/1000):0; }
float dec_gain(struct dec*d,int mode){ const char*t=dec_tag(d,"REPLAYGAIN_TRACK_GAIN"),*a=dec_tag(d,"REPLAYGAIN_ALBUM_GAIN"),*u=mode==2&&*a?a:*t?t:a; float g=*u?atof(u):0; return g>12?12:g<-30?-30:g; }
const char*dec_words(struct dec*d){ for(int k=0;k<2;k++){ AVDictionary*m=k?d->f->streams[d->st]->metadata:d->f->metadata; const AVDictionaryEntry*e=0; while((e=av_dict_iterate(m,e))) if(!strncasecmp(e->key,"lyrics",6)||!strncasecmp(e->key,"unsyncedlyrics",14)) if(strlen(e->value)>8) return e->value; } return ""; }
/* DSD that comes over USB inside of 176.4 kHz samples (DoP): becomes PCM of the same rate, in place. d: 32 bit words, the mark in the uppermost byte, sixteen bits behind it */
void dop_pcm(int32_t*b,int n){ static struct dsd*z; if(!b){ dsd_del(z); z=0; return; } if(!z&&!(z=dsd_new(2,0,0))) return; for(int c=0;c<2;c++) for(int i=0;i<n;i++){ u32 v=b[2*i+c]; u8 x=v>>16,y=v>>8; int k=z->n+2*i; z->h[c][k]=x; z->h[c][k+1]=y; z->b[c][k]=rv[x]; z->b[c][k+1]=rv[y]; } int e=z->n+2*n,nb=2*z->half; for(int i=0;i<n;i++) for(int c=0;c<2;c++){ float v=0; if(2*i+nb<=e){ const u8*h=z->h[c]+2*i,*r=z->b[c]+2*i+nb-1; for(int j=0;j<z->half;j++) v+=z->t[j][h[j]]+z->t[j][r[-j]]; } b[2*i+c]=f24(v)*256; } z->n=e-2*n; for(int c=0;c<2;c++){ memmove(z->h[c],z->h[c]+2*n,z->n); memmove(z->b[c],z->b[c]+2*n,z->n); } }
