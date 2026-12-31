/* Render spring transitions to two software buffers. Compare every pixel
 * with an unconditional redraw into a fresh buffer, even on skipped frames. */
#include "../movie.c"
#include <assert.h>

int scr_q;
enum { NPIX=360*480 };
static u32 src[2][NPIX], fb[2][NPIX], ref[NPIX];
static struct pic pics[2];

static void trace(int sheet,int closing){
    struct spring s={closing,!closing,0};
    ui_dt=.016f;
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
        else d_push(ref,0,key);
        W[0]=saved;
        assert(!memcmp(ref,fb[front],sizeof ref));
    }
    assert(steps && frames && frames<baseline);
    printf("%s %s: %d draws, previously %d, in %d steps\n",sheet?"sheet":"push",
           closing?"close":"open",frames,baseline,steps);
}
int main(void){
    PA=&pics[0]; PB=&pics[1];
    for(int j=0;j<2;j++){
        pics[j].px=src[j];
        for(int i=0;i<NPIX;i++) src[j][i]=0xff000000u|(i*7919u+j*127u);
    }
    for(int i=0;i<4;i++) trace(i>>1,i&1);
}
