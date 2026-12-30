#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <mtd/ubi-user.h>
#define CK(x) do{ if((x)<0) printf("INIT %s: %s\n",#x,strerror(errno)); }while(0)
static char cmd[512];
static void attach(int mtd,int ubi){ struct ubi_attach_req r; memset(&r,0,sizeof r); r.ubi_num=ubi; r.mtd_num=mtd; r.max_beb_per1024=8; int f=open("/dev/ubi_ctrl",O_RDONLY); CK(f); CK(ioctl(f,UBI_IOCATT,&r)); close(f); }
int main(void){ mkdir("/dev",0755); mkdir("/proc",0755); mkdir("/r",0755); CK(mount("d","/dev","devtmpfs",0,0)); CK(mount("p","/proc","proc",0,0)); int c=open("/dev/console",O_RDWR); if(c>=0){ dup2(c,0); dup2(c,1); dup2(c,2); }
    int f=open("/proc/cmdline",O_RDONLY); read(f,cmd,511); close(f); char*p=strstr(cmd,"nand="),arg[200]; char parts[60]="410"; if(p) sscanf(p,"nand=%50s",parts);
    snprintf(arg,200,"cache_file=/dev/vda first_id_byte=0xec second_id_byte=0xa1 third_id_byte=0x00 fourth_id_byte=0x15 parts=%s",parts);
    f=open("/nandsim.ko",O_RDONLY); CK(syscall(SYS_finit_module,f,arg,0)); close(f); unlink("/nandsim.ko"); attach(0,0); attach(1,1);
    CK(mount("ubi0_0","/r","ubifs",0,0)); if(access("/r/usr/bin/hiby_player",0)) printf("INIT no player\n");
    CK(mount("/vm","/r/media",0,MS_BIND,0)); CK(mount("/vm/lcd_tune.sh","/r/usr/bin/lcd_tune.sh",0,MS_BIND,0));
    int k=fork(); if(!k){ setsid(); mknod("/hv",S_IFCHR|0600,(229<<8)); int h=open("/hv",O_RDWR|O_NOCTTY); CK(h); dup2(h,9); chdir("/r"); chroot("."); execl("/media/agent","agent",(char*)0); _exit(1); }
    umount("/proc"); mount("/dev","/r/dev",0,MS_MOVE,0); chdir("/r"); chroot("."); chdir("/"); setenv("PATH","/bin:/sbin:/usr/bin:/usr/sbin",1); execl("/sbin/init","init",(char*)0); execl("/linuxrc","linuxrc",(char*)0); printf("INIT exec failed\n"); for(;;) pause(); }
