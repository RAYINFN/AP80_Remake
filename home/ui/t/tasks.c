/* Exercise the production dismissal and memory pressure paths with a
 * compacting stack. No transport calls are linked into this test. */
#include "../task.c"
#include <assert.h>

struct now N;
struct aps AP;
struct bts BT;
static struct bgtask cards[8];
static int count, radio;

int task_n(void){ return count; }
struct bgtask *task_at(int i){ return i>=0 && i<count ? cards+i : NULL; }
void task_kill(int i){
    assert(task_at(i));
    --count;
    memmove(cards+i,cards+i+1,(count-i)*sizeof(*cards));
}
int radio_on(void){ return radio; }
void ui_dirty(void){}
int spring(struct spring *s,float speed){ (void)speed; s->v=s->to; return 0; }

static int title_end,icons;
const char *home_name(int app){ return app==0?"Music":"Other"; }
int r_btext(int x,int y,int sz,u32 color,const char *s,int max){ return title_end; }
void r_icon(int id,int x,int y,int sz,u32 color){
    assert(id==IC_PLAY && x==title_end+2 && y==Y0-30 && sz==16);
    icons++;
}
static void test_title(void){
    struct bgtask player={.app=0},other={.app=2};
    task_title(&player);
    assert(!icons);
    N.play=1;
    for(int i=0;i<2;i++){
        title_end=i?96:73;
        task_title(&other);
        task_title(&player);
        assert(icons==i+1);
    }
    N.play=0;
    task_title(&player);
    assert(icons==2);
    BT.role=1;
    BT.st=3;
    task_title(&player);
    assert(icons==3);
    BT.role=BT.st=0;
}

int main(void){
    test_title();
    struct page marker={0};
    for(int pos=0;pos<8;++pos){
        count=8;
        for(int i=0;i<count;++i) cards[i].app=i+2;
        cards[pos]=(struct bgtask){.app=0,.top=&marker};
        N.play=1;
        release_card(pos,-120,-500);
        assert(R.flying==-2-pos);
        animate_card();
        assert(count==8);
        R.pos=5;
        clear_tasks();
        clear_tasks();
        assert(count==1 && cards[0].top==&marker && R.pos==0);
        assert(!task_trim());
    }
    N.play=0;
    release_card(0,-120,0);
    assert(R.flying==0);
    AP.st=1;
    animate_card();
    assert(count==1 && R.flying==-1);
    BT.role=2;
    BT.st=3;
    clear_tasks();
    assert(count==1);
    AP.st=2;
    release_card(0,-30,-500);
    animate_card();
    assert(count==0);
    N.bt=1;
    BT.role=1;
    count=3;
    cards[0].app=2;
    cards[1].app=1;
    cards[2].app=0;
    radio=1;
    assert(task_trim() && count==2 && !task_trim());
    clear_tasks();
    assert(count==1 && cards[0].app==0);
    BT.st=2;
    N.play=1;
    clear_tasks();
    assert(count==1);
    N.play=0;
    clear_tasks();
    assert(!count);
    puts("Playback retention, swipe, clear-all and memory trim passed");
}
