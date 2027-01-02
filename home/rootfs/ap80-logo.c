/* Normal Linux only reads MTD. The writer is compiled exclusively into
 * the recovery initramfs and runs after local confirmation. */
#include <errno.h>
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
static unsigned char backup[SIZE], live[SIZE];
#ifdef AP80_RECOVERY_WRITER
static unsigned char verify[BLOCK];
#endif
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

static int fail(const char *msg){ fprintf(stderr,"%s\n",msg); return 1; }

#ifdef AP80_RECOVERY_WRITER
static int rewrite(int fd,int pos,const unsigned char *data){
    struct erase_info_user e={pos,BLOCK};
    int end=BLOCK;
    while(end>0 && data[end-1]==0xff) --end;
    end=(end+2047)&~2047;
    if(ioctl(fd,MEMERASE,&e)<0){ perror("MEMERASE"); return -1; }
    if(lseek(fd,pos,SEEK_SET)!=pos){ perror("seek"); return -1; }
    if(end){
        ssize_t written=write(fd,data,end);
        if(written<0){ perror("NAND write"); return -1; }
        if(written!=end){ fprintf(stderr,"Short write %ld/%d\n",(long)written,end); return -1; }
    }
    if(read_at(fd,verify,BLOCK,pos)) return fail("Block readback failed");
    if(memcmp(verify,data,BLOCK)) return fail("Block verification failed");
    return 0;
}
#else
/* Never ask an older or unknown recovery to interpret our marker.
 * The request is one-shot. Recovery deletes it before showing Cancel. */
static int request(int restore){
    unsigned char header[64];
    int fd=open("/dev/mtd3",O_RDONLY);
    if(fd<0 || read_at(fd,header,sizeof header,0) ||
       memcmp(header,"\x27\x05\x19\x56",4) ||
       memcmp(header+32,"AP80-Recovery-3",sizeof "AP80-Recovery-3"))
        return fail("Requires AP80-Recovery-3. No request sent.");
    close(fd);
    const char *mark="/data/.recovery";
    const char *action=restore?"logo-restore\n":"logo-install\n";
    fd=open(mark,O_CREAT|O_EXCL|O_WRONLY,0600);
    if(fd<0) return fail("Cannot create request or another recovery action is pending");
    int ok=write(fd,action,13)==13 && fsync(fd)==0;
    if(close(fd)<0) ok=0;
    if(ok){
        sync();
        int reset=open("/proc/jz/reset/reset",O_WRONLY);
        if(reset>=0){
            if(write(reset,"recovery\n",9)==9){ close(reset); return 0; }
            close(reset);
        }
    }
    unlink(mark);
    sync();
    return fail("Could not request recovery");
}
#endif

int main(int argc,char **argv){
#ifdef AP80_RECOVERY_WRITER
    if(argc!=3 || (strcmp(argv[1],"install") && strcmp(argv[1],"restore")) ||
       strcmp(argv[2],"/sd/mtd1.bin")) return fail("Invalid recovery action");
    int restore=!strcmp(argv[1],"restore");
    const int mode=O_RDWR;
#else
    if(argc>1 && (!strcmp(argv[1],"install") || !strcmp(argv[1],"restore")))
        return fail("Direct logo writes disabled. Use check, then request-install or request-restore for on-device confirmation.");
    if(argc!=3 || (strcmp(argv[1],"check") && strcmp(argv[1],"request-install") &&
       strcmp(argv[1],"request-restore")) || strcmp(argv[2],"/mnt/sd_0/mtd1.bin"))
        return fail("usage: ap80-logo check|request-install|request-restore /mnt/sd_0/mtd1.bin");
    int check=!strcmp(argv[1],"check"),restore=!strcmp(argv[1],"request-restore");
    const int mode=O_RDONLY;
#endif
    int src=open(argv[2],O_RDONLY);
    struct stat st;
    if(src<0 || fstat(src,&st) || !S_ISREG(st.st_mode) || st.st_size!=SIZE ||
       read_at(src,backup,SIZE,0) || !factory_pixels())
        return fail("Need the original 2.5 MiB AP80 logo backup");
    close(src);
    if(!partition()) return fail("Unexpected mtd1 name or size");
    int fd=open("/dev/mtd1",mode);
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
    if(!stock && !custom){
        /* Only a partially completed operation with known, intact blocks can
         * be restored. Never guess what an unknown or damaged block holds. */
        if(!restore) return fail("Unrecognized logo, stopped");
        for(int pos=0;pos<FRAME;pos+=BLOCK){
            int n=FRAME-pos<BLOCK?FRAME-pos:BLOCK;
            if(memcmp(live+pos,backup+pos,n) &&
               memcmp(live+pos,(unsigned char *)logo+pos,n))
                return fail("Unknown block contents. No writes.");
        }
    }
    if((restore && stock) || (!restore && custom)){
        puts(restore?"Original logo verified":"New logo verified");
        return 0;
    }
#ifndef AP80_RECOVERY_WRITER
    if(check){ puts(stock?"Original logo verified":"New logo verified"); return 0; }
    close(fd);
    return request(restore);
#else
    if(!(info.flags & MTD_WRITEABLE)) return fail("Read-only MTD");
    if(!restore) memcpy(backup,logo,FRAME);
    for(int pos=0;pos<FRAME;pos+=BLOCK){
        if(!memcmp(live+pos,backup+pos,BLOCK)) continue;
        if(rewrite(fd,pos,backup+pos)){
            /* A refused erase must never cause another erase. Verify the
             * entire preimage before saying anything about data loss. */
            fprintf(stderr,"Stopped at 0x%x. No further erase attempted.\n",pos);
            for(int j=0;j<SIZE;j+=BLOCK){
                if(read_at(fd,verify,BLOCK,j)) return fail("Readback failed. State unknown.");
                if(memcmp(verify,live+j,BLOCK)) return fail("Partition changed. Keep the original backup.");
            }
            return fail("Partition unchanged and verified");
        }
    }
    if(read_at(fd,live,SIZE,0) || memcmp(live,backup,SIZE))
        return fail("Final partition verification failed");
    puts(restore?"Original logo restored and verified":"New logo installed and verified");
    return 0;
#endif
}
