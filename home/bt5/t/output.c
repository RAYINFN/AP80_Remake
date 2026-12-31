/* Run without a sound card. Use -ffunction-sections -Wl,--gc-sections -lm -pthread. */
#include "../apbt/out.c"
#include <assert.h>

enum { FRAMES=8192 };
static int32_t input[FRAMES][2], expected[FRAMES][2], actual[FRAMES][2];

/* One pair at a time exercises the scalar path. Batch boundaries must not
 * change the delay, history or the first samples after clock correction. */
static int render(int rate,int block,int32_t (*dst)[2]){
    kinit(rate);
    hn=0;
    frac=0;
    cp=-1;
    int written=0;
    for(int pos=0;pos<FRAMES;){
        ratio=pos<4096?1:pos<6144?1.0003:0.9997;
        int n=block, used;
        if(n>2048-pos%2048) n=2048-pos%2048;
        written+=resample(dst+written,FRAMES-written,&used,input+pos,n);
        assert(used==n);
        pos+=used;
    }
    return written;
}

int main(void){
    for(int i=0;i<FRAMES;i++){
        input[i][0]=(int)((i*7919u)&0xffffff)-8388608;
        input[i][1]=-1-input[i][0];
    }
    int rates[]={44100,48000,88200,96000};
    int blocks[]={17,128,511,1024};
    for(unsigned r=0;r<sizeof rates/sizeof *rates;r++){
        int count=render(rates[r],1,expected);
        assert(count>8000);
        for(unsigned b=0;b<sizeof blocks/sizeof *blocks;b++){
            assert(render(rates[r],blocks[b],actual)==count);
            assert(!memcmp(expected,actual,count*sizeof *actual));
        }
    }
    want=48000;
    rp=wp=RING-37;
    assert(out_put(input[0],1024)==21);
    for(int i=0;i<1024;i++)
        assert(!memcmp(ring[(rp+i)&(RING-1)],input[i],sizeof *ring));
    puts("OK: 16 resampler comparisons and ring wrap");
}
