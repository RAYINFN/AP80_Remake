/* AP80 only. Explicit offline command, never run by init or the updater.
 * Require the user's complete, device-specific factory backup on every run. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <mtd/mtd-user.h>
#include "../ui/boot-logo.h"

enum { SIZE = 0x280000, BLOCK = 0x20000, FRAME = 360*480*4 };
static unsigned char backup[SIZE], live[SIZE], verify[BLOCK];
static unsigned int logo[360*480];

static int read_at(int fd, void *out, int n, int pos){
    if(lseek(fd,pos,SEEK_SET)!=pos) return -1;
    unsigned char *p=out;
    while(n){
        ssize_t r=read(fd,p,n);
        if(r<=0) return -1;
        n-=r;
        p+=r;
    }
    return 0;
}

static int factory_pixels(void){
    unsigned crc=~0u;
    for(int i=0;i<FRAME;i++){
        crc^=backup[i];
        for(int k=0;k<8;k++) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return ~crc==0x8c8f297bu;
}

static int partition(void){
    FILE *f=fopen("/proc/mtd","r");
    if(!f) return 0;
    char line[160],name[64];
    unsigned i,size,erase;
    int ok=0;
    while(fgets(line,sizeof line,f)){
        if(sscanf(line,"mtd%u: %x %x \"%63[^\"]\"",&i,&size,&erase,name)==4 && i==1)
            ok=!strcmp(name,"logo") && size==SIZE && erase==BLOCK;
    }
    fclose(f);
    return ok;
}

static int rewrite(int fd,int pos,const unsigned char *data){
    struct erase_info_user e={pos,BLOCK};
    int end=BLOCK;
    while(end>0 && data[end-1]==0xff) --end;
    end=(end+2047)&~2047;
    if(ioctl(fd,MEMERASE,&e)<0 || lseek(fd,pos,SEEK_SET)!=pos) return -1;
    if(end && write(fd,data,end)!=end) return -1;
    return read_at(fd,verify,BLOCK,pos) || memcmp(verify,data,BLOCK);
}

static int fail(const char *msg){ fprintf(stderr,"%s\n",msg); return 1; }
int main(int argc,char **argv){
    if(argc!=3 || (strcmp(argv[1],"check") && strcmp(argv[1],"install") && strcmp(argv[1],"restore")))
        return fail("usage: ap80-logo check|install|restore /mnt/sd_0/mtd1.bin");
    int check=!strcmp(argv[1],"check"), restore=!strcmp(argv[1],"restore");
    int src=open(argv[2],O_RDONLY);
    struct stat st;
    if(src<0 || fstat(src,&st) || !S_ISREG(st.st_mode) || st.st_size!=SIZE ||
       read_at(src,backup,SIZE,0) || !factory_pixels())
        return fail("Need the original 2.5 MiB AP80 logo backup");
    close(src);
    if(!partition()) return fail("Unexpected mtd1 name or size");
    int fd=open("/dev/mtd1",check?O_RDONLY:O_RDWR);
    struct mtd_info_user info;
    if(fd<0 || fstat(fd,&st) || !S_ISCHR(st.st_mode) || st.st_rdev!=makedev(90,2) ||
       flock(fd,LOCK_EX|LOCK_NB) || ioctl(fd,MEMGETINFO,&info)<0 ||
       info.type!=MTD_NANDFLASH || info.size!=SIZE || info.erasesize!=BLOCK ||
       info.writesize!=2048) return fail("Unexpected or busy MTD device");
    for(long long pos=0;pos<FRAME;pos+=BLOCK)
        if(ioctl(fd,MEMGETBADBLOCK,&pos)!=0) return fail("Bad or unreadable block, stopped");
    if(read_at(fd,live,SIZE,0) || memcmp(live+FRAME,backup+FRAME,SIZE-FRAME))
        return fail("Read error or backup does not match device data");
    boot_logo(logo,0);
    int stock=!memcmp(live,backup,FRAME), custom=!memcmp(live,logo,FRAME);
    if(!stock && !custom && !restore) return fail("Unrecognized logo, stopped");
    if(check){ puts(stock?"Original logo verified":"New logo verified"); return 0; }
    if(!restore) memcpy(backup,logo,FRAME);
    for(int pos=0;pos<FRAME;pos+=BLOCK){
        if(!memcmp(live+pos,backup+pos,BLOCK)) continue;
        if(rewrite(fd,pos,backup+pos)){
            fprintf(stderr,"Failed at 0x%x; attempting rollback\n",pos);
            int failed=0;
            for(int j=pos;j>=0;j-=BLOCK)
                if(memcmp(live+j,backup+j,BLOCK) && rewrite(fd,j,live+j)) failed=1;
            return fail(failed?"Rollback incomplete":"Previous blocks restored");
        }
    }
    if(read_at(fd,live,SIZE,0) || memcmp(live,backup,SIZE))
        return fail("Final partition verification failed");
    puts(restore?"Original logo restored and verified":"New logo installed and verified");
    return 0;
}
