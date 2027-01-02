/* Compare frames submitted by the animation engine with a forced redraw.
 * An optional argument emits the frames for cross-version comparison. */
#include "../movie.c"
#include <assert.h>
#include <stdio.h>
int scr_q;
struct bts BT;
struct now N;
struct aps AP;
static int nice_value,changes;
long rsc(long op,long a,long b,long c,long d,long e,long f){
    if(op==4096) return 20-nice_value;
    assert(op==4097 && !a && !b);
    nice_value=c;
    changes++;
    return 0;
}
static void priority_test(void){
    N.play=1;
    animation_priority();
    N.play=0;
    BT.st=3;
    animation_priority();
    BT.st=0;
    AP.st=1;
    animation_priority();
    assert(changes==0);
    AP.st=0;
    animation_priority();
    assert(nice_value==-6 && changes==1);
    BT.st=3;
    on_=1;
    kind=MV_PUSH;
    last=push_key(0);
    assert(!mv_frame(0));
    assert(nice_value==0 && changes==2);
    unboost();
    assert(changes==2);
    BT.st=0;
}
static int front,failed,flips;
static u32 src[2][360*480],out[2][360*480];
static struct pic pictures[2];
u32 usnow(void){ return 0; }
int scr_begin(int *b,u32 **p){ *b=front^1; *p=out[*b]; return !failed; }
u32 *scr_quick(int b,u32 *p){ return p; }
void scr_flip(void){ front^=1; flips++; }
int main(int argc,char **argv){
    priority_test();
    PA=pictures; PB=pictures+1;
    for(int i=0;i<2;i++){
        pictures[i].px=src[i];
        for(int j=0;j<360*480;j++) src[i][j]=0xff000000u | (j*11371u+i*4567u);
    }
    on_=1;
    mv_from((float[]){222,246,96,96});
    for(int k=0;k<3;k++){
        kind=k==0?MV_ZOOM:k==1?MV_MELT:MV_FADE;
        last=-1;
        W[0].lv=W[1].lv=-1;
        failed=1;
        assert(!mv_frame(0));
        failed=0;
        int draws=0;
        for(int i=0;i<=80;i++){
            float t=i<40?i/40.f:1-(80-i)*.00025f;
            draws+=mv_frame(t);
            int old=front;
            assert(!mv_frame(t));
            last=-1;
            W[front^1].lv=-1;
            assert(mv_frame(t));
            assert(!memcmp(out[old],out[front],sizeof out[0]));
            if(argc>1) fwrite(out[front],1,sizeof out[0],stdout);
        }
        if(argc==1) printf("mode %d: %d draws / 81 steps\n",kind,draws);
    }
    kind=MV_CARD;
    last=-1;
    assert(mv_card(48,92,264,320,20,120,180,0));
    assert(!mv_card(48,92,264,320,20,120,180,0));
    if(argc==1){
        assert(mv_card(48,92,264,320,20,120,180,1));
        assert(memcmp(out[0],out[1],sizeof out[0]));
    }
}
