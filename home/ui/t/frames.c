/* Render spring transitions to two software buffers. Compare every pixel
 * with an unconditional redraw into a fresh buffer, even on skipped frames. */
#include "../movie.c"
#include <assert.h>

int scr_q;
enum { NPIX=360*480 };
static u32 src[2][NPIX], fb[2][NPIX], ref[NPIX];
static struct pic pics[2];

/* Independent per-column reference for the bulk push path. */
static void push_reference(int key){
    int x=key&511, shift=(key>>9)&127, dk=256-(key>>16)*16;
    for(int c=359;c>=0;c--){
        if(c>=x) cp(LN(ref,c),LN(PB->px,c-x),480);
        else {
            int q=x-c;
            dl(LN(ref,c),LN(PA->px,c+shift),480,q<10?dk*(206+5*q)>>8:dk);
        }
    }
}

static void test_scaler(void){
    u32 line[488] __attribute__((aligned(32)));
    for(int a=0;a<8;a++) for(int n=1;n<=480;n++){
        int dv=480*65536/n;
        memset(line,0,sizeof line);
        sc(line+a,PA->px,123<<16,dv/2,dv,n);
        for(int j=0;j<n;j++) assert(line[a+j]==LN(PA->px,123)[(dv/2+j*dv)>>16]);
        assert(!line[a+n] && (!a || !line[a-1]));
    }
}

static void trace(int sheet,int closing,float dt){
    struct spring s={closing,!closing,0};
    ui_dt=dt;
    int frames=0, steps=0, prev=-1, front=0, old=-1, baseline=0;
    memset(W,0,sizeof W);
    W[0].lv=W[1].lv=-1;
    while(spring(&s,sheet?16.5f:18)){
        float t=s.v;
        if(closing?t<.003f:t>.997f) break;
        assert(++steps<100);
        int old_key=(int)(s.v*4096);
        baseline+=old_key!=old;
        old=old_key;
        int key=sheet?sheet_key(t,0):push_key(t);
        if(key!=prev){
            front^=1;
            if(sheet) d_sheet(fb[front],front,key);
            else d_push(fb[front],front,key);
            prev=key;
            frames++;
        }
        /* Preserve the actual double-buffer history across reference draws. */
        __typeof__(W[0]) saved=W[0];
        W[0].lv=-1;
        if(sheet) d_sheet(ref,0,key);
        else push_reference(key);
        W[0]=saved;
        assert(!memcmp(ref,fb[front],sizeof ref));
    }
    assert(steps && frames && frames<=baseline);
    printf("%s %s: %d draws, previously %d, in %d steps\n",sheet?"sheet":"push",
           closing?"close":"open",frames,baseline,steps);
}
int main(void){
    PA=&pics[0]; PB=&pics[1];
    for(int j=0;j<2;j++){
        pics[j].px=src[j];
        for(int i=0;i<NPIX;i++) src[j][i]=0xff000000u|(i*7919u+j*127u);
    }
    test_scaler();
    puts("OK: 3840 scaling cases");
    for(int i=0;i<4;i++) trace(i>>1,i&1,.016f);
    puts("60 Hz spring traces");
    for(int i=0;i<4;i++) trace(i>>1,i&1,1.f/60);
}
