/* A page the player still draws itself (none in normal use): its picture is shown as a page, fingers go to it. */
#include "ui.h"
#include "loop.h"
#include "sys.h"
#include "apps.h"
static const struct pclass guest_page; static u32 gone_;
static void draw(struct page*p){ const struct image*im=guest_image(); r_rect(0,0,360,480,0xff000000); if(im) r_image(im,0,0,360,480,0,255,0); hit(1,0,0,360,480,H_DRAG|H_QUIET); }
static int event(struct page*p,struct ev*e){ if(e->t==EV_DOWN) guest_touch(0,e->x,e->y); else if(e->t==EV_DRAG) guest_touch(1,e->x,e->y); else if(e->t==EV_UP) guest_touch(2,e->x,e->y); return 1; }
static const struct pclass guest_page={"guest",PF_ROOT|PF_FULL|PF_NOBAR,0,0,draw,event,0};
static void ok_(int id,struct dlg*d){ dlg_close(); }
/* an update was called off because the internal storage could not be copied to the card (left by upkeep.sh) */
static void told(void){ static int done; static u32 t; if(done) return; if(!t) t=msnow(); if(msnow()-t<3000||!ui_idle()||dlg_on()) return; done=1; struct kst s; if(k_lstat("/data/.upkeep_fail",&s)<0) return; k_unlink("/data/.upkeep_fail"); dlg_new(T("系统没有更新","Not updated"),T("内部存储没能备份到 SD 卡，为避免丢失数据，更新已取消。请检查 SD 卡后再试。","The internal storage could not be copied to the SD card, so the update was cancelled.")); dlg_btn(1,1,T("知道了","OK")); dlg_show(ok_); }
void guest_pass(void){ if(!nav_top()) return; if(lang_first()) return; told(); struct page*p=nav_find(&guest_page); if(guest_on()){ gone_=0; if(!p) nav_open(&guest_page,0,NAV_FADE); } else if(p){ if(!gone_) gone_=msnow()|1; else if(msnow()-gone_>250){ gone_=0; nav_drop(p); } } }
