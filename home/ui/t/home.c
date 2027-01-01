/* Exercise the actual gesture-release handler and desktop page spring. */
#include "../ui.c"
#include "../home.c"
#include <assert.h>

static void release(int dy,int vy,int visible){
    struct ev e={.t=EV_PAN1,.dy=dy,.vy=vy};
    G.mode=GM_HOME;
    G.home=1;
    G.vis=visible;
    G.ph=0;
    gest_ev(NULL,&e);
    assert(G.mode==0 && G.ph==(visible?GP_BACK:0));
}

int main(void){
    ui_dt=1.f/60;
    for(int visible=0;visible<=1;visible++){
        pg=(struct spring){1,1,0};
        release(-10,-200,visible);
        assert(pg.to==1);
        release(-80,0,visible);
        assert(pg.to==0 && pg.v==1);
        for(int i=0;i<90;i++) spring(&pg,15);
        assert(pg.v==0);
        release(-80,0,visible);
        assert(pg.to==0 && pg.v==0);
        pg=(struct spring){.8f,1,3};
        release(-20,-400,visible);
        assert(pg.to==0 && pg.vel==0);
    }
    puts("OK: home swipe, cancelled swipe, fling and no snapshot");
}
