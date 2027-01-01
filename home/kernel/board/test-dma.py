"""Compile the full AP80 DMA path with mock MMIO, IRQs and coherent memory."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).with_name('ap80-dma.c').read_text()
mock = r'''
#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t u32, dma_addr_t;
typedef int64_t s64;
typedef int irqreturn_t;
#define IRQ_HANDLED 1
#define __init
#define __iomem
#define BIT(n) (1U << (n))
#define GPIO_PB(n) (32+n)
#define CPM_CLKGR 0
#define CPM_LPCDR 1
#define CKSEG1ADDR(x) regs
#define DMA_BIT_MASK(n) 0xffffffffU
#define GPIOF_IN 0
#define GFP_KERNEL 0
#define IRQF_TRIGGER_RISING 1
#define BUILD_BUG_ON(x) assert(!(x))
#define IS_ERR(x) false
#define PTR_ERR(x) (-ENOMEM)
#define wmb() ((void)0)
#define pr_info(...) ((void)0)
#define pr_err(...) ((void)0)
#define msecs_to_jiffies(t) (t)
#define ktime_to_ns(t) (t)
struct platform_device_info { const char *name; int id; u32 dma_mask; };
struct platform_device { int dev; };
struct completion { int n; };
static struct platform_device device;
static u32 regs[64], cpm[2], starts, writes, frees, allocations;
static s64 now;
static void *cookie;
static irqreturn_t (*handler)(int, void *);
#define cpm_inl(n) cpm[n]
#define ktime_get() now
static u32 readl(void *p) { return *(u32 *)p; }
static void writel(u32 value, void *p);
static void init_completion(struct completion *c) { c->n = 0; }
static void complete(struct completion *c) { assert(!c->n++); }
static void wait_for_completion_timeout(struct completion *c, int ms);
static struct platform_device *platform_device_register_full(struct platform_device_info *i)
{ return &device; }
static void platform_device_unregister(struct platform_device *d) { assert(!cookie); }
static void *dma_alloc_coherent(int *d, size_t n, u32 *addr, int flags);
static void dma_free_coherent(int *d, size_t n, void *p, u32 addr) { assert(!cookie); frees++; }
static int gpio_request_one(int pin, int flags, const char *name) { assert(pin == 51); return 0; }
static void gpio_free(int pin) { assert(!cookie); }
static int gpio_to_irq(int pin) { return 71; }
static int request_irq(int irq, irqreturn_t (*fn)(int, void *), int flags, const char *name, void *p)
{ assert(irq == 71 && flags == 1); cookie = p; handler = fn; return 0; }
static void free_irq(int irq, void *p) { assert(cookie == p); cookie = NULL; }
'''
tests = r'''
enum scenario { NORMAL, LATE, NO_TE, NO_EOF, BAD_ID, UNDERFLOW, NO_MEMORY, LOST_CLOCK };
static enum scenario test;
static struct surface surfaces[2];
#define REG(n) regs[(n)/4]
#define ADDRESS(i) (0x00800000 + (i)*0x00100000)
static void *dma_alloc_coherent(int *d, size_t n, u32 *addr, int flags)
{
    assert(n == sizeof(struct surface) && allocations < 2);
    if (test == NO_MEMORY && allocations == 1) return NULL;
    *addr = ADDRESS(allocations);
    return &surfaces[allocations++];
}
static void writel(u32 value, void *p)
{
    writes++;
    if (p == &REG(MCTRL)) {
        unsigned int i = starts & 1;
        struct surface *s = &surfaces[i];
        assert(!(REG(MSTATE) & 1) && !(REG(STATE) & END_FRAME));
        assert(REG(DA0) == ADDRESS(i) && value == 0x125 + 2);
        assert(s->command.next == ADDRESS(i)+32 && s->command.buffer == ADDRESS(i)+64);
        assert(s->command.cmd == 0x24000001 && s->command.pos == 2 && s->gram[0] == 0x2c2c2c2c);
        assert(s->pixels.next == ADDRESS(i) && s->pixels.buffer == ADDRESS(i)+128);
        assert(s->pixels.cmd == 0x4402a300 && s->pixels.id == FRAME_ID+i);
        assert(s->pixels.pos == 0x2d000000 && s->pixels.size == 0xff1df167);
        starts++;
    }
    *(u32 *)p = value;
}
static void wait_for_completion_timeout(struct completion *c, int ms)
{
    struct run *r = cookie;
    unsigned int i;
    assert(ms == 3000);
    if (test == NO_TE) return;
    for (i=0; i<180 && !c->n; i++) {
        now += 16666667;
        if (starts) {
            REG(MCTRL) &= ~2U;
            REG(MSTATE) = test == LATE && (i & 1);
            REG(STATE) = test == NO_EOF ? 0 : END_FRAME;
            REG(FID0) = test == BAD_ID ? 42 : FRAME_ID+((starts-1)&1);
            if (test == UNDERFLOW) REG(STATE) |= UNDERRUN;
            if (test == LOST_CLOCK) cpm[0] = BIT(23);
        }
        handler(71, r);
    }
    assert(c->n == 1);
    handler(71, r);
    if (test == NORMAL || test == LATE) {
        assert(starts == 60 && r->finished == 60 && !r->active);
        assert(r->skipped == (test == LATE ? 60 : 0));
        assert(r->last-r->first == 16666667LL * (test == LATE ? 120 : 60));
    } else assert(starts == 1 && r->active);
}
static void reset(enum scenario s)
{
    test = s;
    starts = writes = frees = allocations = 0;
    memset(regs, 0, sizeof(regs)); cpm[0] = cpm[1] = 0;
    REG(CFG) = 0x9000000d; REG(CTRL) = 8; REG(MCTRL) = 0x125;
    REG(MCFG_NEW) = 0x4001; REG(DA0) = 0x123400; REG(STATE) = END_FRAME;
}
int main(void)
{
    unsigned int i;
    for (i=NORMAL; i<=LOST_CLOCK; i++) {
        reset(i);
        int ret = ap80_dma_test();
        if (i == NORMAL || i == LATE)
            assert(ret == 0 && frees == 2 && REG(DA0) == 0x123400);
        else if (i == NO_TE) assert(ret == -ETIMEDOUT && frees == 2 && !writes);
        else if (i == NO_MEMORY) assert(ret == -ENOMEM && frees == 1 && !writes);
        else assert(ret < 0 && !frees && !cookie);
    }
    reset(NORMAL); REG(MCTRL) = 1;
    assert(ap80_dma_test() == -EBUSY && !writes && !allocations);
    reset(NORMAL); REG(MSTATE) = 1;
    assert(ap80_dma_test() == -EBUSY && !writes && !allocations);
    reset(NORMAL); cpm[1] = BIT(26);
    assert(ap80_dma_test() == -EAGAIN && !writes && !allocations);
    puts("DMA descriptor, alternation, late TE, stale/missing EOF, ID, timeout and ownership checks passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'test'
    subprocess.run(['cc', '-std=gnu11', '-O2', '-Wall', '-Werror', '-x', 'c', '-', '-o', exe],
                   input=mock + src[src.index('#define WIDTH'):] + tests, text=True, check=True)
    subprocess.run([exe], check=True)
