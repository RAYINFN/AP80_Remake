/* Minimal PID 1 for the Malta-only initramfs. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#define KNOB "/proc/sys/kernel/ap80_wakeup"
#define CHECK(x) do { if (!(x)) { dprintf(2,"FAIL line %d errno %d\n",__LINE__,errno); _exit(1); } } while(0)

static void expect(char value)
{
    char c;
    int fd=open(KNOB,O_RDONLY);
    CHECK(fd>=0 && read(fd,&c,1)==1 && c==value);
    close(fd);
}

static void change(char value,int valid)
{
    int fd=open(KNOB,O_WRONLY);
    CHECK(fd>=0);
    int n=write(fd,&value,1);
    CHECK(valid ? n==1 : (n<0 && errno==EINVAL));
    close(fd);
}

/* Exercise a normal foreground waiter against a nice +10 background task.
 * This checks forward progress only. QEMU timing is not a device benchmark. */
static void exercise(void)
{
    int p[2],status;
    CHECK(pipe(p)==0);
    pid_t child=fork();
    CHECK(child>=0);
    if(!child){
        close(p[0]);
        CHECK(!setpriority(PRIO_PROCESS,0,10));
        for(int i=0;i<128;i++){
            for(volatile int j=0;j<20000;j++) {}
            CHECK(write(p[1],"x",1)==1);
        }
        _exit(0);
    }
    close(p[1]);
    for(int i=0;i<128;i++){
        char c;
        CHECK(read(p[0],&c,1)==1 && c=='x');
    }
    close(p[0]);
    CHECK(waitpid(child,&status,0)==child && status==0);
}

int main(void)
{
    CHECK(!mount("proc","/proc","proc",0,0));
    CHECK(!setpriority(PRIO_PROCESS,0,-2));
    expect('0');
    exercise();
    change('1',1);
    expect('1');
    change('2',0);
    expect('1');
    exercise();
    change('0',1);
    expect('0');
    dprintf(1,"AP80-CFS-PASS default=0 enabled=1 invalid=rejected restored=0\n");
    for(;;) pause();
}
