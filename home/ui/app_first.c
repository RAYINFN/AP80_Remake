/* First start uses the same chrome, language choices and icons as the player. */
#include "ui.h"
#include "sys.h"
#include "apps.h"
#include "shell.h"

enum { G_HI, G_LANG, G_DONE };
enum { I_NEXT=1, I_BACK, I_LANG=100 };
static const struct pclass first_page;

void first_pass(void){
    if(!gset(3) && nav_top() && !nav_has(&first_page))
        nav_open(&first_page,G_HI,NAV_NONE);
}

static void guide_bar(int step){
    int y=(NAV_Y+SH)/2;
    shell_footer_base();
    if(step!=G_HI){
        r_icon(IC_BACK,45-14,y-14,28,hot(I_BACK)?th->accent:th->text);
        hit(I_BACK,0,NAV_Y,90,SH-NAV_Y,0);
    }
    if(step==G_LANG) return;
    const char *action=step==G_HI ? "继续 / Continue" : T("进入音乐库","Open library");
    r_ctext(90,180,y+7,18,hot(I_NEXT)?th->text:th->accent,action);
    hit(I_NEXT,90,NAV_Y,180,SH-NAV_Y,0);
}

static void draw(struct page *p){
    r_rect(0,0,SW,SH,th->bg);
    if(p->a==G_HI){
        head(SETTING_X,T("欢迎使用 AP80","Welcome to AP80"),0);
        scr_draw_logo();
    }else{
        list_begin(p,NAV_Y);
        ls.dividers=1;
        if(p->a==G_LANG){
            language_rows(I_LANG);
        }else{
            const char *label[]={T("返回","Back"),T("全屏播放","Now playing"),
                                 T("音乐库","Music library"),T("设置","Settings")};
            for(int i=0;i<4;i++){
                int y=row(0,label[i],0,0,0);
                if(y>=0) r_icon(shell_icons[i],SW-SETTING_X-28,y+(ROW_H-28)/2,28,th->text);
            }
        }
        list_end(p);
        head(SETTING_X,p->a==G_LANG?"选择语言 / Language":T("底栏操作","Navigation"),0);
    }
    guide_bar(p->a);
}

static int event(struct page *p,struct ev *e){
    if(e->t!=EV_TAP) return 1;
    if(e->id==I_BACK && p->a!=G_HI){
        nav_back();
    }else if(p->a==G_LANG && e->id>=I_LANG && e->id<I_LANG+COUNT(lang_z)){
        sset(5,e->id-I_LANG);
        ui_lang();
        nav_open(&first_page,G_DONE,NAV_FADE);
    }else if(e->id==I_NEXT && p->a==G_HI){
        nav_open(&first_page,G_LANG,NAV_FADE);
    }else if(e->id==I_NEXT && p->a==G_DONE){
        sset(3,1);
        while(nav_top() && nav_top()->c==&first_page) nav_back();
    }
    return 1;
}
static const struct pclass first_page={"first",PF_ROOT|PF_GUIDE,0,0,draw,event,0};
