"""Run the production SFC reader against the official uImage and a mock FIFO."""
from pathlib import Path
import hashlib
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
#include <stdbool.h>
#ifdef TEST_ROOT
#define __init
#define crc32_le(prev,p,n) (~crc32(~(prev),p,n))
#define ROOT_SIZE 0x4000000U
static int ap80_root_register(int (*fetch)(u32,u32*,bool), u32 oob)
{
    assert(oob == 64 || oob == 128);
    return 0;
}
#else
#define AP80_MONITOR
#endif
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
#ifdef AP80_CHAIN
static u8 lab[WINDOW];
static unsigned int skip_blocks, bad_page, recovery_reads, lab_size;
static bool normal_lab, recovery_lab;
#endif
static u32 regs[32], data[544], nwords, cursor, id, row, c0, b0;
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
#ifdef AP80_CHAIN
        assert(width == 3 && !nwords && addr >= KERNEL_ROW && addr < ROOT_ROW);
        assert((addr < RECOVERY_ROW) == (slot_start == KERNEL_ROW));
        if (addr >= RECOVERY_ROW) recovery_reads++;
        row = addr;
        break;
#endif
#ifdef TEST_ROOT
        if (root_mode) {
            assert(width == 3 && !nwords && addr >= ROOT_ROW && addr < ROOT_ROW + ROOT_SIZE/NAND_PAGE);
            row = addr;
            break;
        }
#endif
        assert(width == 3 && !nwords && addr == KERNEL_ROW + row);
        row++;
        break;
    case 0x03:
#ifdef AP80_CHAIN
    {
        u32 index = row - slot_start;
        u32 skip = slot_start == KERNEL_ROW ? skip_blocks * BLOCK_ROWS : 0;
        bool use_lab = slot_start == KERNEL_ROW ? normal_lab : recovery_lab;
        assert(width == 3 && !addr && (nwords == 512 || nwords == 528 || nwords == 544));
        memset(data, 0xff, sizeof(data));
        if (index < skip) {
            assert(index % BLOCK_ROWS <= bad_page && nwords > 512);
            if (index % BLOCK_ROWS == bad_page) data[512] = 0xffffff00;
        } else if (index - skip < WINDOW/NAND_PAGE) {
            memcpy(data, (use_lab ? lab : image)+(index-skip)*NAND_PAGE, NAND_PAGE);
            if (corrupt == index + 1) data[3] ^= 1;
        }
        break;
    }
#endif
#ifdef TEST_ROOT
        if (root_mode) {
            assert(width == 3 && !addr && (nwords == 512 || nwords == 512 + root_chip->oob/4));
            memset(data, 0xff, sizeof(data));
            data[0] = row;
            if (row == ROOT_ROW + 1) data[512] = 0xffffff00;
            break;
        }
#endif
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
#ifdef AP80_CHAIN
#include "test-chain.c"
#else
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
#ifdef TEST_ROOT
    root_mode = true;
    for (i = 0; i < 13; i++) {
        const struct nand_part *p = &ap80_parts[i];
        u32 buf[544];
        u32 raw = 0xff | ((p->key >> 8) << 8) | ((p->key & 255) << 16);
        if (p->key == 0xefaa) raw |= 0x21000000;
        if (p->key == 0xb148 || p->key == 0xb248) raw = (raw & ~255U) | 0xc8;
        reset(raw);
        if (p->key == 0xc951 || p->key == 0xbf21) {
            assert(register_root() == -EOPNOTSUPP);
            continue;
        }
        assert(register_root() == 0 && p == root_chip);
        assert(!root_read_page(0, buf, true) && buf[512] == 0xffffffff);
        assert(!root_read_page(1, buf, true) && buf[512] == 0xffffff00);
        assert(!root_read_page(32767, buf, false) && buf[0] == ROOT_ROW + 32767);
        assert(root_read_page(32768, buf, false) == -ERANGE);
        assert(transfer(0x13, KERNEL_ROW, 3, NULL, 0) == -EINVAL);
        assert(transfer(0x13, ROOT_ROW-1, 3, NULL, 0) == -EINVAL);
        assert(transfer(0x13, ROOT_ROW+32768, 3, NULL, 0) == -EINVAL);
        c0 = p->ecc[7 & (strlen(p->ecc)-1)] == 'X' ? 0x70 : 0x20;
        assert(root_read_page(0, buf, false) == -EBADMSG);
        assert(!root_read_page(1, buf, true) && buf[512] == 0xffffff00);
        if (p->key == 0xc8b1 || p->key == 0xb248) {
            c0 = 0x30;
            assert(root_read_page(0, buf, false) == -EIO);
        }
        b0 = 0;
        assert(root_read_page(0, buf, false) == -EACCES);
    }
    puts("Rootfs: 11 gated profiles, 2 refusals, OOB, partition bounds and ECC failures passed");
#endif
    return 0;
}
#endif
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
    reader = driver[driver.index('#define NAND_PAGE'):driver.index('#ifdef AP80_MONITOR\nint misc_init_r')] + '#endif\n'
    root_reader = (here/'ubi/root.inc').read_text().replace('#include "ap80-ro.h"', '')
    code = mock + reader + '\n#ifdef TEST_ROOT\n' + root_reader + '\n#endif\n' + tests
    subprocess.run(['cc', '-Wall', '-Werror', '-O2', '-I', root, '-x', 'c', '-', '-lz',
                    '-o', root/'test'], input=code, text=True, check=True)
    subprocess.run([root/'test', image], check=True)
    subprocess.run(['cc', '-DTEST_ROOT', '-Wall', '-Werror', '-O2', '-I', root, '-x', 'c', '-', '-lz',
                    '-o', root/'test-root'], input=code, text=True, check=True)
    subprocess.run([root/'test-root', image], check=True)
    if len(sys.argv) == 2:
        lab = Path(sys.argv[1])
        digest = hashlib.sha256(lab.read_bytes()).digest()
        (root/'pin.inc').write_text(','.join(map(str, digest)))
        (root/'sha256.h').write_text('''#include <openssl/sha.h>
#define SHA256_SUM_LEN 32
#define sha256_csum_wd(p,n,out,chunk) SHA256(p,n,out)
static u8 stage[0x500000];
#define STAGE_ADDR stage
static int selected;
static int test_setenv(const char *key, const char *value)
{
    assert(!strcmp(key, "bootcmd") && !strcmp(value, "bootm 0x80c00000"));
    selected++;
    return 0;
}
#define setenv test_setenv
''')
        subprocess.run(['cc', '-DAP80_CHAIN', '-Wall', '-Werror', '-O2', '-I', root,
                        '-I', here.parent/'uboot', '-I', here, '-x', 'c', '-', '-lz', '-lcrypto',
                        '-o', root/'chain'], input=code, text=True, check=True)
        subprocess.run([root/'chain', image, lab], check=True)
