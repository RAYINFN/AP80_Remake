/* Simulate the AXP, RTC and suspend boundary without accessing host power. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned u32;
#define MAX(a,b) ((a)>(b)?(a):(b))
static struct { int plug; } cn;
static int status,usb,key,sys_end,timer_fail,mem_fail;
static int sleeps,connect_at,press_at;
static u32 now,alarm_s,early;
static int bat_reg(int reg,int *q){
    assert(reg==0);
    q[0]=status;
    return status>=0;
}
static int ulive(void){ return usb; }
static int input_waiting(void){ return key; }
static u32 boot_s(void){ return now; }
static int rtc_at(u32 sec){
    if(timer_fail) return 0;
    alarm_s=sec;
    return 1;
}
static int uwrite(const char *file,const char *value){
    assert(!strcmp(file,"/sys/power/state") && !strcmp(value,"mem"));
    assert(alarm_s && alarm_s<=120 && ++sleeps<10);
    if(mem_fail) return -1;
    now+=early?early:alarm_s;
    if(sleeps==connect_at) status=0x20;
    if(sleeps==press_at) key=1;
    return 0;
}
#include "../standby.h"

static void reset(void){
    assert(!alarm_s);
    status=usb=cn.plug=key=sys_end=timer_fail=mem_fail=0;
    now=early=sleeps=connect_at=press_at=0;
}
int main(void){
    for(int i=0;i<256;i++)
        assert(external_power(i)==!!((i&128)||(i&32)));
    int blocked[]={0x20,0x80,0xa0,-1};
    for(int i=0;i<4;i++){
        reset();
        status=blocked[i];
        assert(standby_wait(60,0)==STAY_DARK && !sleeps);
        status=0;
        assert(!power_hold());
    }
    reset();
    usb=1;
    assert(standby_wait(0,0)==STAY_DARK && !sleeps);
    reset();
    connect_at=2;
    assert(standby_wait(0,0)==STAY_DARK && now==240 && power_blocked);
    reset();
    connect_at=1;
    assert(standby_wait(60,0)==STAY_DARK && now==60);
    reset();
    early=7;
    connect_at=1;
    assert(standby_wait(0,0)==STAY_DARK && now==7);
    reset();
    press_at=1;
    assert(standby_wait(120,0)==WAKE_USER);
    reset();
    early=10;
    assert(standby_wait(0,0)==WAKE_USER);
    reset();
    assert(standby_wait(300,0)==IDLE_OFF && now==300 && sleeps==3);
    reset();
    timer_fail=1;
    assert(standby_wait(0,0)==NO_TIMER && !sleeps);
    reset();
    mem_fail=1;
    assert(standby_wait(0,0)==STAY_DARK && sleeps==1);
    reset();
    puts("OK: AXP, USB, standby insertion, RTC, key, auto-off and failures");
}
