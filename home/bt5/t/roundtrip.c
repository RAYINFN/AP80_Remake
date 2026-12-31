/* Codec loopback, no Bluetooth controller required. Link with apbt codec objects. */
#include "../apbt/ap.h"
#include <assert.h>

int verbose;
void say(const char *fmt,...){}
static int codec, packets, frames, nonzero;
static int receive(const u8 *p,int n,int samples){
    static int32_t pcm[8192*2];
    if(codec!=C_APTX){
        assert(n>12);
        bdec_ts=((u32)p[4]<<24)|(p[5]<<16)|(p[6]<<8)|p[7];
        p+=12;
        n-=12;
    }
    int decoded=bdec(p,n,pcm,8192);
    assert(decoded>=0&&decoded<=8192);
    for(int i=0;i<2*decoded;i++){
        assert(pcm[i]>=-8388608&&pcm[i]<=8388607);
        nonzero|=pcm[i]!=0;
    }
    frames+=decoded;
    packets++;
    return 0;
}

int main(void){
    u8 cfg[16]={0,0,1,0,2,51};
    int32_t pcm[2*512];
    for(int i=0;i<512;i++){
        pcm[2*i]=(i%128-64)*30000;
        pcm[2*i+1]=-pcm[2*i];
    }
    for(codec=0;codec<C_N;codec++){
        frames=packets=nonzero=0;
        assert(!bdec_open(codec,48000));
        assert(!benc_open(codec,48000,1,cfg,1000,receive));
        for(int i=0;i<64;i++) assert(benc(pcm,512)>=0);
        printf("codec %d: %d packets, %d frames\n",codec,packets,frames);
        assert(packets>10&&frames>=30000&&frames<=32768&&nonzero);
        benc_close();
        bdec_close();
    }
}
