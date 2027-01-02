"""Check the production read-only MTD adapter with a synthetic NAND backend."""
from pathlib import Path
import subprocess
import tempfile

header = Path(__file__).with_name('ubi')/'ap80-ro.h'
src = '\n'.join(line for line in header.read_text().splitlines() if not line.startswith('#include'))
mock = r'''
#include <assert.h>
#include <stdbool.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <sys/types.h>
typedef uint32_t u32;
typedef uint8_t u8;
#define __init
#define THIS_MODULE 0
#define MTD_NANDFLASH 4
#define DEFINE_MUTEX(n) int n
#define mutex_lock(p) assert(!(*(p))++)
#define mutex_unlock(p) assert((*(p))-- == 1)
#define DECLARE_BITMAP(n,b) u8 n[b]
#define test_bit(i,p) ((p)[i])
#define set_bit(i,p) ((p)[i]=1)
#define min_t(t,x,y) ((t)(x)<(t)(y)?(t)(x):(t)(y))
#define cond_resched() ((void)0)
struct mtd_info {
    const char *name;
    unsigned int type,flags,size,erasesize,writesize,writebufsize,owner,oobsize;
    int (*_block_isbad)(struct mtd_info *, loff_t);
    int (*_read)(struct mtd_info *, loff_t, size_t, size_t *, u_char *);
    struct { int failed,corrected; } ecc_stats;
};
static int mtd_device_register(struct mtd_info *m, void *unused, int n)
{
    assert(m->flags==0 && m->size==67108864 && m->erasesize==131072);
    return 0;
}
'''
test = r'''
static int fail = -1;
static unsigned int calls;
static int backend(u32 page, u32 *buf, bool marker)
{
    assert(page < 32768 && root_lock == 1);
    calls++;
    if (page == fail) return -EBADMSG;
    memset(buf, page & 255, ROOT_PAGE);
    if (marker) {
        assert(page % 64 < 2);
        buf[512] = (page == 129 || page == 192) ? 0 : ~0U;
    }
    return page == 66;
}
int main(void)
{
    u8 buf[4096];
    size_t n;
    unsigned int before;
    struct mtd_info *m = &root_mtd;
    assert(ap80_root_register(backend, 63) == -EINVAL);
    assert(!ap80_root_register(backend, 128));
    assert(m->_block_isbad(m, -1) == -EINVAL);
    assert(m->_block_isbad(m, ROOT_SIZE) == -EINVAL);
    assert(!m->_read(m, ROOT_ERASE-1, 2, &n, buf) && n == 2 && buf[0]==63 && buf[1]==64);
    assert(!m->_read(m, ROOT_SIZE-1, 1, &n, buf) && n==1 && buf[0]==255);
    assert(!m->_read(m, ROOT_SIZE, 0, &n, buf) && !n);
    assert(m->_read(m, -1, 1, &n, buf)==-EINVAL && !n);
    assert(m->_read(m, ROOT_SIZE-1, 2, &n, buf)==-EINVAL && !n);
    assert(m->_read(m, ROOT_ERASE*2-1, 2, &n, buf)==-EIO && n==1 && buf[0]==127);
    assert(m->_block_isbad(m, 3*ROOT_ERASE)==1);
    before = calls;
    assert(m->_block_isbad(m, 2*ROOT_ERASE)==1 && calls==before);
    fail = 256;
    assert(m->_block_isbad(m, 4*ROOT_ERASE)==-EBADMSG);
    fail = -1;
    assert(!m->_block_isbad(m, 4*ROOT_ERASE));
    fail = 67;
    assert(m->_read(m, 66*ROOT_PAGE, 4096, &n, buf)==-EBADMSG && n==2048);
    assert(m->ecc_stats.corrected==1 && m->ecc_stats.failed==1 && !root_lock);
    puts("MTD bounds, OOB markers, cache, retry, short reads and ECC checks passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/'test'
    subprocess.run(['cc', '-O2', '-Wall', '-Werror', '-x', 'c', '-', '-o', exe],
                   input=mock+src+test, text=True, check=True)
    subprocess.run([exe], check=True)
