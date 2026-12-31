/* Render the same scenes into rotating buffers and fresh snapshots.
 * With an argument, emit full frames for byte comparison across builds. */
#include "../gfx.h"
#include <assert.h>
#include <stdio.h>
static u32 fb[2][SW*SH] __attribute__((aligned(32)));
static u16 wall[SH][SW+8];
static struct image img={wall,SW,SH,SW+8,1,IM_565};
static int front=0,step;
int scr_q;
u32 g_stamp;
int scr_front(void){ return front; }
int scr_begin(int *b,u32 **out){ *b=front^1; *out=fb[*b]; return 1; }
u32 *scr_quick(int b,u32 *p){ return p; }
void scr_flip(void){ front^=1; }

static void scene(void){
    r_rect(0,0,SW,SH,0xff203456);
    if(step%4!=3) r_image(&img,0,0,SW,SH,step%4==1?38:0,step%4==2?170:255,0);
    int x=(step*37)%420-72;
    r_shadow(x,72,96,96,26,14,7,0x68000000);
    r_grad(x,72,96,96,26,ALLC,0xff148bad,0xffbf5311);
    r_push(0,0,157);
    r_grad(0,200,SW,145,24,ALLC,0xff112233,0xffaabbcc);
    r_pop();
    r_grad(0,0,SW,60,0,0,0x66000000,0);
}
int main(int argc,char **argv){
    for(int y=0;y<SH;y++) for(int x=0;x<SW;x++) wall[y][x]=y*317+x*57;
    for(step=0;step<48;step++){
        int b=1-front;
        if(step%3==1){
            memset(fb[b],0xcd,sizeof fb[b]);
            r_known(b,NULL);
        }
        if(step%7==6) r_forget();
        r_begin(); scene(); assert(r_end());
        struct pic *pic=r_pic(scene);
        assert(pic && !memcmp(pic->px,fb[front],sizeof fb[0]));
        r_picfree(pic);
        r_begin(); scene(); assert(!r_end());
        if(argc>1) fwrite(fb[front],1,sizeof fb[0],stdout);
    }
    if(argc==1) puts("OK: 48 frames, tile reuse, invalidation, opacity and clipping");
}
