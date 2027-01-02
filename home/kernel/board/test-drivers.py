"""Run actual key sampling and SLCD snapshot routines against simulated I/O."""
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
keys = (here / 'ap80-keys.c').read_text()
slcd = (here / 'ap80-slcd.c').read_text()
code = r'''
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t u32;
#define BIT(n) (1U << (n))
#define __iomem
#define CPM_CLKGR 0
#define CPM_LPCDR 1
#define CKSEG1ADDR(x) regs
static u32 regs[64], cpm[2], reads;
#define cpm_inl(n) cpm[n]
static u32 readl(void *addr) { reads++; return *(u32 *)addr; }
struct seq_file { char text[512]; };
#define seq_printf(s, ...) sprintf((s)->text + strlen((s)->text), __VA_ARGS__)
#define seq_puts(s, str) strcat((s)->text, str)
struct gpio_keys_button { int gpio, code, active_low; };
struct input_dev { int code, value, sync; };
static int level;
static int gpio_get_value(int pin) { assert(pin == 41); return level; }
static void input_report_key(struct input_dev *d, int code, int val)
{ d->code = code; d->value = val; }
static void input_sync(struct input_dev *d) { d->sync++; }
'''
code += keys[keys.index('struct ap80_key {'):keys.index('static irqreturn_t')]
code += slcd[slcd.index('#define LCD_CTRL'):slcd.index('static int ap80_slcd_open')]
code += r'''
int main(void)
{
    struct input_dev input = {0};
    struct gpio_keys_button button = {41, 164, 1};
    struct ap80_key key = {&input, &button};
    struct seq_file s = {0};
    ap80_sample(&key);
    assert(input.code == 164 && input.value == 1 && input.sync == 1);
    level = 1;
    ap80_sample(&key);
    assert(input.value == 0 && input.sync == 2);
    cpm[0] = BIT(23);
    ap80_slcd_show(&s, NULL);
    assert(!reads);
    cpm[0] = 0;
    cpm[1] = BIT(26);
    ap80_slcd_show(&s, NULL);
    assert(!reads);
    cpm[1] = 0;
    regs[0x30/4] = 8;
    regs[0x34/4] = 0x24;
    regs[0xa4/4] = 5;
    regs[0xa8/4] = 1;
    s.text[0] = 0;
    ap80_slcd_show(&s, NULL);
    assert(strstr(s.text, "enable=1 dma=1 single=1 te_wait=1 busy=1 eof=1 underrun=1"));
    regs[0xa4/4] = 0x101;
    s.text[0] = 0;
    ap80_slcd_show(&s, NULL);
    assert(strstr(s.text, "single=0 te_wait=0"));
    puts("AP80 mock GPIO/SLCD checks passed");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    test = Path(tmp) / 'test'
    subprocess.run(['cc', '-Wall', '-Werror', '-x', 'c', '-', '-o', test],
                   input=code, text=True, check=True)
    subprocess.run([test], check=True)
