#pragma once
/* AXP status register 0: ACIN and VBUS presence. A full battery can
 * stop drawing current while either input is still connected. */
static int external_power(int status){ return (status & 0xa0)!=0; }

/* A failed sample cannot prove that the cable is absent. Retry through
 * the existing power poll, without starting another polling thread. */
static int power_blocked=1;
static int power_hold(void){
    int q[4];
    power_blocked=!bat_reg(0,q) || external_power(q[0]);
    return power_blocked || cn.plug || ulive();
}

enum wake_reason { NO_TIMER, STAY_DARK, WAKE_USER, IDLE_OFF };
enum { POWER_PROBE_SECONDS=120 };

/* No USB enumeration or wake interrupt is guaranteed on a wall charger.
 * Bound the time spent suspended between power samples, without lighting
 * the display or starting the radio on a timer-only wake. */
static enum wake_reason standby_wait(int off,u32 busy){
    for(;;){
        int left=off-(int)(boot_s()-busy);
        int delay=off && left<POWER_PROBE_SECONDS ? MAX(left,5) : POWER_PROBE_SECONDS;
        if(!rtc_at(delay)) return NO_TIMER;
        if(input_waiting() || sys_end || power_hold()){
            rtc_at(0);
            return STAY_DARK;
        }
        u32 start=boot_s();
        int rc=uwrite("/sys/power/state","mem");
        u32 now=boot_s(),elapsed=now-start;
        rtc_at(0);
        if(rc<0 || !elapsed) return STAY_DARK;
        int held=power_hold();
        if(input_waiting()) return WAKE_USER;
        if(held || sys_end) return STAY_DARK;
        if(off && (int)(now-busy)>=off) return IDLE_OFF;
        if(elapsed+1<(u32)delay) return WAKE_USER;
    }
}
