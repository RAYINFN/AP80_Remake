/* Run without a sound card. Use -ffunction-sections -Wl,--gc-sections -lm -pthread. */
#include "../apbt/out.c"
#include <assert.h>

static int writes,filter_writes,filter_value,left,right,port;
void say(const char *fmt,...){ assert(0); }
int ctl_set(const char *name,int value){
    writes++;
    if(!strcmp(name,"Digital Filter")){
        filter_writes++;
        filter_value=value;
    } else if(!strcmp(name,L_VOL)) left=value;
    else if(!strcmp(name,R_VOL)) right=value;
    else if(!strcmp(name,PORT)) port=value;
    else assert(0);
    return 0;
}
static void test_controls(void){
    struct controls active={0};
    out_set(160,170,2);
    out_filter(3);
    assert(writes==0);
    assert(!apply_controls(&active,requested));
    assert(filter_value==3&&filter_writes==1&&left==160&&right==170&&port==2);
    int initial=writes;
    assert(!apply_controls(&active,requested)&&writes==initial);
    for(int i=0;i<8;i++){
        out_filter(i);
        assert(!apply_controls(&active,requested)&&filter_value==i);
    }
    out_filter(8);
    out_set(110,120,2);
    assert(!apply_controls(&active,requested));
    assert(left==110&&right==120&&filter_writes==9&&filter_value==7);
    out_set(130,130,1);
    assert(!apply_controls(&active,requested)&&port==1&&filter_writes==10);
    active.port=0;
    assert(!apply_controls(&active,requested)&&filter_writes==11);
    puts("OK: 8 filters, live volume, balance, port change and DAC reopen");
}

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

/* Feed the same stream through the production ring reader. The second
 * block straddles the ring boundary, and the third must bypass staging. */
static void test_reader(int rate,int count){
    int32_t scratch[1024][2];
    kinit(rate);
    hn=0;
    frac=0;
    cp=-1;
    want=rate;
    rp=wp=RING-1300;
    out_put(input[0],FRAMES);
    int written=0;
    for(int pos=0;pos<FRAMES;pos+=1024){
        ratio=pos<4096?1:pos<6144?1.0003:0.9997;
        int m=read_block(scratch,actual+written,1024,pos!=0);
        if(pos==2048||pos==3072){
            assert(m==1024);
        } else {
            assert(m==0);
            assert(!memcmp(scratch,input+pos,sizeof scratch));
            int used;
            m=resample(actual+written,FRAMES-written,&used,scratch,1024);
            assert(used==1024);
        }
        written+=m;
        rp+=1024;
    }
    assert(written==count && rp==wp);
    assert(!memcmp(actual,expected,count*sizeof *actual));
}

int main(void){
    test_controls();
    for(int i=0;i<FRAMES;i++){
        input[i][0]=(int)((i*7919u)&0xffffff)-8388608;
        input[i][1]=-1-input[i][0];
    }
    int rates[]={44100,48000,88200,96000};
    int blocks[]={17,128,511,1024};
    for(unsigned r=0;r<sizeof rates/sizeof *rates;r++){
        int count=render(rates[r],1,expected);
        assert(count>8000);
        test_reader(rates[r],count);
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
    puts("OK: 16 resampler comparisons, 4 direct PCM comparisons and ring wrap");
}
