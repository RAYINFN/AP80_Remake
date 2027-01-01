#pragma once
/* AXP 00: ACIN/VBUS present or valid. Also honour active charging
 * (01 bit 6) if the input flags disagree during a cable transition. */
static int external_power(const int *q){
    return (q[0]&0xf0) || (q[1]&0x40);
}

/* A failed sample cannot prove that the cable is absent. Retry through
 * the existing power poll, without starting another polling thread. */
static int power_blocked=1;
static int power_hold(void){
    int q[4];
    power_blocked=!bat_reg(0,q) || external_power(q);
    return power_blocked || cn.plug || ulive();
}

enum wake_reason { NO_TIMER, FREEZE_FAILED, STAY_DARK, WAKE_USER, IDLE_OFF };

/* A periodic alarm can look like a power key on the AP80. Arm the RTC
 * only for the user's idle power-off deadline, once per suspend. */
static enum wake_reason standby_wait(int off,u32 busy){
    if(input_waiting() || sys_end || power_hold()) return STAY_DARK;
    if(off){
        int left=off-(int)(boot_s()-busy);
        if(left<=0) return IDLE_OFF;
        if(!rtc_at(MAX(left,5))) return NO_TIMER;
        if(input_waiting() || sys_end || power_hold()){
            rtc_at(0);
            return STAY_DARK;
        }
    }
    u32 start=boot_s();
    /* Linux 3.10 exposes suspend-to-idle as freeze. Never fall back to
     * suspend-to-RAM on a failed write. */
    int rc=uwrite("/sys/power/state","freeze");
    u32 now=boot_s();
    if(off) rtc_at(0);
    bt_ev("freeze rc=%d elapsed=%d s",rc,now-start);
    if(rc<0) return FREEZE_FAILED;
    if(now==start) return STAY_DARK;
    int held=power_hold();
    if(input_waiting()) return WAKE_USER;
    if(held || sys_end) return STAY_DARK;
    if(off && (int)(now-busy)>=off) return IDLE_OFF;
    return WAKE_USER;
}
