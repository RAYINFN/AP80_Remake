/* Exercise mount, UMS and FM transitions without USB hardware or a real card. */
#include "../ui.h"
#include "../sys.h"
#include "../apps.h"
#include "../shell.h"
#include <assert.h>
static int mounted=1, starts, running;
static int card_stat(const char *path, struct kst *st){
    st->dev=mounted && !strcmp(path,SD) ? 2 : 1;
    return 0;
}
static int start_scan(const char *const *argv){
    assert(!running && mounted && !strcmp(argv[1],"-m"));
    starts++;
    return running=901;
}
#define k_stat card_stat
#define k_open(path,flags,mode) (-1)
#define k_unlink(path) (0)
#define run_go start_scan
#define run_alive(pid) (running==(pid))
#include "../sys.c"

void __wrap_apd(const char *fmt,...){}

/* Intercept power requests at the UI/device boundary. */
static int requested=-1;
void __wrap_pw_go(int restart){ requested=restart; }

static void power_test(void){
    shell_power();
    struct dlg *d=dlg_cur();
    assert(d && d->n==2 && d->nb==1);
    d->fn(d->b[0].id,d);
    assert(!dlg_on() && requested==-1);
    shell_power();
    assert(shell_key(116,2) && !dlg_on() && requested==-1);
    shell_power();
    ui_now=msnow()+10001;
    shell_tick();
    assert(!dlg_on() && requested==-1);
    for(int i=0;i<2;i++){
        shell_power();
        d=dlg_cur();
        assert(d && d->it[i].k==D_ROW);
        d->fn(d->it[i].id,d);
        assert(!dlg_on() && requested==i);
    }
}

int main(void){
    sd_pass(100);
    scan_pass(100);
    assert(starts==1);
    /* A short UMS cycle may elapse between two card polls. */
    running=0;
    scan_stop();
    sd_hold=1;
    cn.usb=C_DISK;
    scan_pass(200);
    assert(starts==1);
    cn.usb=C_NONE;
    lun_off();
    sd_pass(300);
    scan_pass(300);
    assert(starts==2);
    /* A slow previous process must not consume the next mount event. */
    sc_cancelled=1;
    sd_hold=1;
    lun_off();
    sd_pass(400);
    scan_pass(400);
    assert(starts==2);
    running=0;
    scan_pass(500);
    assert(starts==3);
    scan_pass(600);
    assert(starts==3);

    /* A completed scan is published once, after the current gesture.
     * Detaching the card cancels any unpublished results. */
    running=0;
    scan_pass(700);
    int generation=scan_gen;
    touching=sc_pending=1;
    scan_pass(800);
    assert(sc_pending && scan_gen==generation);
    touching=0;
    scan_pass(900);
    scan_pass(1000);
    assert(!sc_pending && scan_gen==generation+1);
    sc_pending=1;
    scan_stop();
    scan_pass(1100);
    assert(!sc_pending && scan_gen==generation+1);

    struct page *root=nav_open(&home_page,0,NAV_NONE);
    for(hp=-1;hp<=0;hp++){
        radio_open();
        assert(nav_top()==root && !radio_on() && !dlg_on());
    }
    hp=1;
    radio_open();
    assert(radio_on() && nav_top()!=root);
    hp_pass(1000); /* simulated headset read fails */
    assert(!radio_on() && nav_top()==root);
    power_test();
    return 0;
}
