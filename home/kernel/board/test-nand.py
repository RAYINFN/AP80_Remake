"""Run the production SFC reader against the official uImage and a mock FIFO."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
stock = Path(os.environ.get('AP80_STOCK', here.parents[2]/'firmware/official/2.3/update.upt'))
driver = (here / 'ap80-nand.c').read_text()
mock = r'''
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <zlib.h>
typedef uint32_t u32;
typedef uint8_t u8;
#define AP80_MONITOR
#define SFC_BASE 0x10000
#define CPM_BASE 0x20000
#define GPIO_BASE 0x30000
#define ARRAY_SIZE(a) (sizeof(a)/sizeof((a)[0]))
#define yield_page() ((void)0)
#define udelay(n) ((void)0)
#define report(...) ((void)0)
static u32 readl(void *);
static void writel(u32, void *);
'''
tests = r'''
static u32 regs[32], data[512], nwords, cursor, id, row, c0, b0;
static u8 image[WINDOW];
static unsigned int reads, writes, changed, stalled, gated, corrupt, overrun;
static u32 readl(void *ptr)
{
    uintptr_t offset = (uintptr_t)ptr;
    if (offset == CPM_BASE+0x20) return gated ? 4 : 0;
    if (offset == CPM_BASE+0x74) return 0;
    if (offset >= GPIO_BASE) return offset == GPIO_BASE+0x40 ? PA_SFC : 0;
    offset -= SFC_BASE;
    if (offset == 0x1000) {
        assert(cursor < nwords);
        return data[cursor++];
    }
    if (offset == 0x68) {
        if (stalled && writes) return 32;
        if (overrun && writes) return 2;
        if (cursor < nwords) return 4 | (nwords == 1 ? 1U : 16U) << 16;
        return regs[0x68/4];
    }
    assert(offset < sizeof(regs));
    return regs[offset/4];
}
static void writel(u32 value, void *ptr)
{
    uintptr_t off = (uintptr_t)ptr - SFC_BASE;
    u32 conf = regs[0x14/4], addr = regs[0x30/4], width = (conf>>26)&7;
    assert(off < sizeof(regs));
    writes++;
    regs[off/4] = value;
    if (off == 0x6c) regs[0x68/4] &= ~value;
    if (off != 0x64 || value != 1) return;
    assert(!(regs[0] & ((1<<13)|(1<<6))) && (regs[0] & 56) == 8);
    assert((conf & 0xff000000) == ((width << 26) | (1 << 24)));
    nwords = (regs[0x2c/4]+3)/4;
    cursor = 0;
    assert(!!(conf & (1<<16)) == !!nwords);
    switch (conf & 0xffff) {
    case 0x9f:
        assert(nwords == 1 && width <= 1);
        data[0] = (width ? id >> 8 : id) ^ (changed && reads >= 2);
        reads++;
        break;
    case 0x0f:
        assert(nwords == 1 && width == 1 && (addr == 0xb0 || addr == 0xc0));
        data[0] = addr == 0xb0 ? b0 : c0;
        break;
    case 0x13:
        assert(width == 3 && !nwords && addr == KERNEL_ROW + row);
        row++;
        break;
    case 0x03:
        assert(width == 3 && !addr && nwords == 512 && row && row <= WINDOW/NAND_PAGE);
        memcpy(data, image+(row-1)*NAND_PAGE, NAND_PAGE);
        if (corrupt == row) data[3] ^= 1;
        break;
    default: assert(0 && "forbidden opcode");
    }
    regs[0x68/4] = 16;
}
static void reset(u32 raw)
{
    memset(regs, 0, sizeof(regs));
    regs[0] = 0x88; regs[0x70/4] = 31;
    nwords = cursor = row = reads = writes = c0 = changed = stalled = gated = corrupt = overrun = 0;
    id = raw; b0 = 16;
}
int main(int argc, char **argv)
{
    unsigned int i;
    FILE *f = fopen(argv[1], "rb");
    assert(f && fread(image, 1, sizeof(image), f) == 2502902);
    fclose(f);
    assert(ARRAY_SIZE(ap80_parts) == 13);
    for (i=0; i<13; i++) {
        const struct nand_part *p = &ap80_parts[i], *found = NULL;
        u32 raw = 0xff | ((p->key >> 8) << 8) | ((p->key & 255) << 16);
        if (p->key == 0xefaa) raw |= 0x21000000;
        if (p->key == 0xb148 || p->key == 0xb248) raw = (raw & ~255U) | 0xc8;
        reset(raw);
        assert(!read_id(&found) && found == p);
        reset(raw);
        assert(ap80_nand_verify() == 0 && row == (2502902+2047)/2048);
        assert(regs[0] == 0x88 && regs[0x70/4] == 31 && regs[0x14/4] == 0);
        printf("%04x %s: %u pages OK\n",p->key,p->name,row);
    }
    reset(0x21aaefff); corrupt = 1; assert(ap80_nand_verify() == -EBADMSG && row == 1);
    reset(0x21aaefff); corrupt = 2; assert(ap80_nand_verify() == -EBADMSG && row > 2);
    reset(0x21aaefff); c0 = 0x20; assert(ap80_nand_verify() == -EBADMSG);
    reset(0x21aaefff); c0 = 1; assert(ap80_nand_verify() == -ETIMEDOUT && !row);
    reset(0x21aaefff); b0 = 0; assert(ap80_nand_verify() == -EACCES && !row);
    reset(0x21aaefff); changed = 1; assert(ap80_nand_verify() == -EIO && !row);
    reset(0x21aaefff); gated = 1; assert(ap80_nand_verify() == -EAGAIN && !writes);
    reset(0x21aaefff); stalled = 1; assert(ap80_nand_verify() == -ETIMEDOUT);
    reset(0x21aaefff); overrun = 1; assert(ap80_nand_verify() == -EIO);
    reset(0x22aaefff); assert(ap80_nand_verify() == -ENODEV && !row);
    reset(0xffffffff); assert(ap80_nand_verify() == -ENODEV && !row);
    reset(0); assert(transfer(0x06, 0, 0, NULL, 0) == -EINVAL && !writes);
    assert(transfer(0x13, KERNEL_ROW-1, 3, NULL, 0) == -EINVAL && !writes);
    assert(transfer(0x13, KERNEL_ROW+WINDOW/NAND_PAGE, 3, NULL, 0) == -EINVAL && !writes);
    puts("Read-only bounds, CRC, ECC, FIFO, timeout and unknown ID tests passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    subprocess.run([sys.executable, here/'storage.py', '--stock', stock, '--emit', root/'nand.inc'], check=True)
    image = root/'image'
    if stock.is_dir():
        image = stock/'UIMAGE.BIN'
    else:
        with stock.open('rb') as f:
            f.seek(53479424)
            image.write_bytes(f.read(2502902))
    code = mock + driver[driver.index('#define NAND_PAGE'):driver.index('int misc_init_r')].rsplit('#ifdef AP80_MONITOR', 1)[0] + tests
    subprocess.run(['cc', '-Wall', '-Werror', '-O2', '-I', root, '-x', 'c', '-', '-lz',
                    '-o', root/'test'], input=code, text=True, check=True)
    subprocess.run([root/'test', image], check=True)
