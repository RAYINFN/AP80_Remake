"""Exercise the compiled panel writer and TE counter on mocked registers."""
from pathlib import Path
import subprocess
import tempfile
import sys

here = Path(__file__).resolve().parent
source = (here / 'ap80-panel.c').read_text()
stock = Path(sys.argv[1]) if len(sys.argv) > 1 else here / '../../../firmware/official/2.3/update.upt'
code = r'''
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
typedef uint32_t u32;
typedef int64_t s64;
#define __iomem
#define __init
#define __initconst
#define BIT(n) (1U << (n))
#define ARRAY_SIZE(a) (sizeof(a)/sizeof(*(a)))
#define GPIO_PA(n) (n)
#define GPIO_PB(n) (32+n)
#define GPIO_PC(n) (64+n)
#define CPM_CLKGR 0
#define CPM_LPCDR 1
static u32 regs[64], cpm[2], cmds, data, wait_us, writes, delay, stuck, low;
#define cpm_inl(n) cpm[n]
static int gpio_get_value(int pin) { return pin != low; }
static u32 readl(void *reg) { return *(u32 *)reg; }
static void writel(u32 val, void *reg) {
    assert(reg == &regs[0xac/4]);
    if (val & BIT(30)) cmds++; else data++;
    if (++writes == stuck) regs[0xa8/4] = 1;
}
static void udelay(unsigned int n) { delay += n; }
static void usleep_range(u32 lo, u32 hi) { wait_us += lo; }
struct completion { int n; };
static void complete(struct completion *done) { done->n++; }
typedef int irqreturn_t;
#define IRQ_HANDLED 1
static s64 now;
#define ktime_get() now
#define ktime_to_ns(n) (n)
'''
code += source[source.index('#define TE_PIN'):source.index('extern int __init ap80_dma_test')]
code += source[source.index('static int __init panel_idle'):source.index('static int __init ap80_measure_te')]
code += r'''
int main(void) {
    struct te_window w = {0};
    int i;
    regs[0] = 0x8000000d;
    regs[0x30/4] = 8;
    regs[0xb8/4] = 0x4000;
    regs[0xa4/4] = 5;
    assert(panel_write(regs) == -EBUSY);
    regs[0xa4/4] = 4;
    cpm[0] = BIT(23);
    assert(panel_write(regs) == -EAGAIN);
    cpm[0] = 0;
    low = 16;
    assert(panel_write(regs) == -EBUSY && writes == 0);
    low = 0;
    assert(panel_write(regs) == 0);
    assert(cmds == 123 && data == 212 && wait_us == 98000);
    writes = 0;
    stuck = 4;
    assert(panel_write(regs) == -ETIMEDOUT && writes == 4 && delay == 2000);
    for (i = 0; i < 40; i++) {
        now = 16666667LL * i;
        ap80_te_irq(0, &w);
    }
    assert(w.edges == 31 && w.done.n == 1 && w.last-w.first == 500000010LL);
    puts("SSD2805 command/data/delay, DMA exclusion, timeout and TE capture passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    subprocess.run([sys.executable, here/'panel.py', stock, root/'ssd2805.inc'], check=True)
    subprocess.run(['cc', '-std=gnu89', '-Wall', '-Werror', '-I', root, '-x', 'c',
                    '-', '-o', root/'test'], input=code, text=True, check=True)
    subprocess.run([root/'test'], check=True)
