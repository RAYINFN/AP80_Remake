#include "../movie.c"
#include <assert.h>
int scr_q;
static int grabs,flips,forgot,known,fail;
static u32 pixels[360*480], display[360*480];
static struct pic pic;
long rsc(long op,long a,long b,long c,long d,long e,long f){ assert(op==4097); return 0; }
void r_picfree(struct pic*p){}
void r_forget(void){ forgot++; }
void r_known(int i,const struct pic*p){ assert(i==1 && p==&pic); known++; }
void r_known_mid(int i,const struct pic*p,int low){ assert(0); }
int scr_begin(int*i,u32**p){ grabs++; *i=1; *p=display; return !fail; }
u32*scr_quick(int i,u32*p){ return p; }
void scr_flip(void){ flips++; }
int main(void){
    pic.px=pixels;
    for(int i=0;i<360*480;i++) pixels[i]=i*7919u;
    for(int i=0;i<2;i++){
        on_=1; PA=PB=&pic;
        mv_stop(i);
        assert(!memcmp(display,pixels,sizeof display));
        assert(grabs==i+1 && flips==grabs && known==grabs && !forgot);
    }
    on_=1; mv_stop(-1);
    fail=1; on_=1; mv_stop(0);
    assert(forgot==2 && flips==2 && grabs==3);
    for(u32 x=0;x<256;x++) for(u32 y=0;y<256;y++){
        u32 a=x*0x010101,b=y*0x010101,c=mx(a,b,128);
        ml(&a,&a,&b,1,128);
        assert(a==c);
    }
    puts("OK: single final submission, cancel, grab failure and midpoint blend");
}
