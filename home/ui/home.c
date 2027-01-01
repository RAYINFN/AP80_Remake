#include "ui.h"
#include "sys.h"
#include "shell.h"
#include "apps.h"
/* ---- wallpaper: 360 x 480, 16 bit, mapped from a file so that the kernel may drop it ---- a file of an older system is 720 wide: its middle */
static struct image wall; static u32 wall_z; static void*wall_m; int wall_ver;
static void wall_load(void){ static int have=-1; static u32 lt; if(!wall.px&&have==wall_ver){ if((int)(msnow()-lt)<700){ ui_after(750); return; } have=-1; } if(have==wall_ver) return; lt=msnow(); have=wall_ver; if(wall_m) S2(4091,wall_m,wall_z); wall_m=0; memset(&wall,0,sizeof wall); struct kst s; int f=k_open(WALL,0,0); if(f<0) return; if(!k_stat(WALL,&s)&&(s.size==720*480*2||s.size==360*480*2)){ wall_m=k_map(f,s.size); int o=s.size==720*480*2,tw=0; const u16*q=wall_m; if(wall_m&&o){ /* an upright picture stood there twice, side by side */ tw=1; for(int i=0;i<360*480&&tw;i+=37){ const u16*r=q+i/360*720+i%360; if(*r!=r[360]) tw=0; } } if(wall_m){ wall=(struct image){(u16*)wall_m+(o&&!tw?180:0),360,480,o?720:360,r_gen(),IM_565}; wall_z=s.size; } } k_close(f); }
void home_wall(int dim){ wall_load(); if(wall.px) r_image(&wall,0,0,360,480,0,255,0); else r_grad(0,0,360,480,0,0,0xff1c2c4a,0xff090c12); if(dim) r_rect(0,0,360,480,A(0,dim)); }
const struct image*home_img(void){ wall_load(); return wall.px?&wall:0; }
