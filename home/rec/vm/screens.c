/* Offline render and event regression. No devices or partitions are opened. */
#define main recovery_entry
#include "../src/recovery.c"
#undef main
#include <assert.h>

static void snapshot(const char *name){
    FILE *f=fopen(name,"wb");
    assert(f && fwrite(cv,1,sizeof cv,f)==sizeof cv);
    assert(!fclose(f));
}
int main(void){
    static u32 rotated[W*H];
    boot_logo(rotated,1);
    boot_logo(&cv[0][0],0);
    for(int y=0;y<H;y++) for(int x=0;x<W;x++)
        assert((cv[y][x]|0xff000000u)==rotated[(W-1-x)*H+y]);
    snapshot("logo.bgrx");
    strcpy(ck_ver,"4.2.3");
    go(P_MENU);
    fading=0;
    key(114); key(114);
    assert(sel==A_UP && hit(180,MENU_Y+RH*A_UP+40)==A_UP);
    assert(cv[MENU_Y+RH*A_UP+2][LEFT+1]==C_SEL);
    assert(cv[MENU_Y+RH*A_BOOT+2][LEFT+1]==C_BG);
    assert(hit(180,MENU_Y+4*RH)==-1);
    snapshot("menu.bgrx");
    key(164);
    assert(page==P_ASK && btn==0);
    snapshot("confirm.bgrx");
    fading=0;
    key(164);
    assert(page==P_MENU);
    act(A_RESET);
    assert(page==P_ASK && btn==0);
    assert(hit(180,ASK_Y-1)==-1 && hit(180,ASK_Y)==0 && hit(180,H-1)==1);
    assert(cv[ASK_Y+1][LEFT+1]==C_SEL && cv[H-1][LEFT+1]==C_BG);
    snapshot("reset.bgrx");
    fading=0;
    ts.x=150; ts.y=H-20; ts.down=1; touch();
    assert(press==1);
    ts.y=100; touch(); ts.down=0; touch();
    assert(page==P_ASK && btn==0 && press==-1);
    key(114); assert(btn==1 && cv[H-1][LEFT+1]==C_SEL);
    key(115); assert(btn==0);
    ts.y=ASK_Y+30; ts.down=1; touch(); ts.down=0; touch();
    assert(page==P_MENU);
    for(int a=A_LOGO;a<=A_STOCK;a++){
        ask=job=a;
        go(P_ASK);
        assert(btn==0);
        snapshot(a==A_LOGO?"install.bgrx":"restore.bgrx");
        choose(0);
        assert(page==P_MENU);
        go(P_ASK);
        choose(1);
        assert(page==P_CARD && job==a);
        msg=E_FLASH;
        go(P_MSG);
        assert(btn==0);
        choose(1);
        assert(page==P_ASK && btn==0);
        choose(0);
        act(A_UP);
        choose(1);
        assert(page==P_CARD && job==A_UP);
    }
    msg=E_BAD;
    go(P_MSG);
    snapshot("error.bgrx");
    go(P_CARD);
    assert(!fading);
    boot_logo(&old[0][0],0);
    assert(!memcmp(old,cv,sizeof cv));
    sd_prompt=1;
    draw();
    assert(!memcmp(old,cv,300*sizeof cv[0]));
    assert(memcmp(old,cv,sizeof cv));
    go(P_WORK);
    assert(!fading && !sd_prompt);
    assert(cv[BARY][BARX]==0x303030);
    filled=BARW*3/5;
    d_bar();
    snapshot("update.bgrx");
    for(int y=0;y<H;y++) for(int x=0;x<W;x++){
        u32 expected=rotated[(W-1-x)*H+y]&0xffffff;
        if(y>=BARY && y<BARY+BARH && x>=BARX && x<BARX+BARW)
            expected=x<BARX+filled?C_GOLD:0x303030;
        assert(cv[y][x]==expected);
    }
    filled=BARW;
    d_bar();
    assert(cv[BARY+BARH-1][BARX+BARW-1]==C_GOLD);
    puts("Screen tests passed");
    return 0;
}
