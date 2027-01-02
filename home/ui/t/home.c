#include "../ui.c"
#include <assert.h>

extern const struct pclass home_page;
static int closed;
static void count_close(struct page*p){ closed++; }
static const struct pclass test_page={.name="test",.close=count_close};

/* Compare the dialog hit rectangle on every frame, including the first
   frame after an editor has been dismissed or replaced. */
static int dialog_frame(void){
    ui_dt=.016f;
    ui_now+=16;
    r_begin();
    nz=0;
    ui_dialogs();
    for(int i=0;i<nz;i++)
        if(!Z[i].id && Z[i].x0==30 && Z[i].x1==330) return Z[i].y0;
    return -1;
}
static void dialog_test(void){
    dlg_new(0,0);
    dlg_add(D_ROW,1,"");
    dlg_show(0);
    int center=dialog_frame();
    assert(center>180);
    for(int mode=0;mode<3;mode++){
        dlg_new(0,0);
        dlg_edit("","",-1,32);
        dlg_show(0);
        int raised=dialog_frame();
        assert(raised>0 && raised<center);
        for(int i=0;i<40;i++) assert(dialog_frame()==raised);
        if(mode!=0){
            dlg_close();
            assert(dialog_frame()==raised);
            if(mode==2){
                for(int i=0;i<5;i++) assert(dialog_frame()==raised);
                assert(dialog_frame()==-1);
            }
        }
        dlg_new(0,0);
        dlg_add(D_ROW,1,"");
        dlg_show(0);
        for(int i=0;i<40;i++) assert(dialog_frame()==center);
        assert(!ime_height());
    }
    dlg_close();
}
int main(void){
    dialog_test();
    struct scroll list={.max=120,.y=115,.v=4200};
    scroll_step(&list,.016f);
    assert(list.y==120 && list.v==0);
    list.v=-4200;
    scroll_step(&list,.016f);
    assert(list.y>0 && list.y<120 && list.v<0);
    scroll_step(&list,.016f);
    assert(list.y==0 && list.v==0);
    /* Drag past each end, then reverse by ten pixels without releasing. */
    tc.down=1;
    tc.s=&list;
    tc.mode=M_SCROLL;
    tc.y=200;
    list.on=1;
    ui_touch(1,40,270,10000);
    assert(list.y==0);
    ui_touch(1,40,260,20000);
    assert(list.y==10);
    ui_touch(1,40,110,30000);
    assert(list.y==120);
    ui_touch(1,40,120,40000);
    assert(list.y==110);
    ui_touch(2,40,120,150000);
    assert(!list.on && !tc.down);
    struct page *root=nav_open(&home_page,0,NAV_NONE);
    assert(root && root==nav_top());
    nav_back();
    assert(nav_top()==root);
    settings_open();
    struct page *settings=nav_top();
    assert(settings->below==root);
    nav_open(&test_page,1,NAV_PUSH);
    nav_replace(&test_page,2);
    assert(closed==1 && nav_top()->a==2 && nav_top()->below==settings);
    nav_back();
    assert(closed==2 && nav_top()==settings);
    nav_open(&test_page,3,NAV_PUSH);
    nav_home();
    assert(closed==3 && nav_top()==root && !nav_has(&test_page));
    return 0;
}
