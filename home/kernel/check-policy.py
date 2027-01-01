"""Compile the patched CFS decision functions with a controlled virtual clock."""
from pathlib import Path
import sys
import subprocess
import tempfile

source = (Path(sys.argv[1]) / "kernel/sched/fair.c").read_text()
start = source.index("static unsigned long\nwakeup_gran(")
end = source.index("static void set_last_buddy", start)
test = r"""
#include <stdint.h>
#include <assert.h>
#include <stdbool.h>
typedef int64_t s64;
struct task_struct { int nice, mm; };
struct sched_entity { struct task_struct *task; uint64_t vruntime; };
#define ACCESS_ONCE(x) (x)
#define TASK_NICE(p) ((p)->nice)
#define entity_is_task(se) ((se)->task!=0)
#define task_of(se) ((se)->task)
static int sysctl_ap80_wakeup;
static unsigned long sysctl_sched_wakeup_granularity=1000000;
/* Isolate the threshold before the unchanged CFS weight conversion. */
#define calc_delta_fair(g,se) (g)
""" + source[start:end] + r"""
int main(void) {
    struct task_struct a={10,1}, b={-2,1};
    struct sched_entity cur={&a,750000}, next={&b,0};
    assert(check_entity_preempt(&cur,&next,true)==0);
    sysctl_ap80_wakeup=1;
    for(int i=-20;i<=19;i++) for(int j=-20;j<=19;j++){
        a.nice=i; b.nice=j;
        assert(wakeup_preempt_entity(&cur,&next)==0);
        int expected=0;
#ifdef CONFIG_AP80_CFS_WAKEUP
        expected=i>=5 && j<=-2;
#endif
        assert(check_entity_preempt(&cur,&next,true)==expected);
    }
    a.nice=10; b.nice=-2;
    cur.task=0;
    assert(check_entity_preempt(&cur,&next,true)==0);
    cur.task=&a;
    b.mm=0;
    assert(check_entity_preempt(&cur,&next,true)==0);
    b.mm=1;
    cur.vruntime=0;
    assert(check_entity_preempt(&cur,&next,true)==-1);
    cur.vruntime=500000;
    assert(check_entity_preempt(&cur,&next,true)==0);
    cur.vruntime=1000001;
    assert(check_entity_preempt(&cur,&next,true)==1);
}
"""
with tempfile.TemporaryDirectory() as d:
    for flags in ([], ["-DCONFIG_AP80_CFS_WAKEUP"]):
        binary = Path(d) / "policy"
        subprocess.run(["cc","-O2",*flags,"-x","c","-","-o",binary],
                       input=test,text=True,check=True)
        subprocess.run([binary],check=True)
print("OK: 1600 nice pairs per configuration, bounds, groups and buddy selection")
