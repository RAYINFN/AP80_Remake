/* guest side of the test: commands from ttyS1, screen pictures to the raw disk vdb */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <termios.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <linux/netlink.h>
static int e0=-1,e1=-1; struct ev{ int s,u; unsigned short t,c; int v; };
static void ev(int f,int t,int c,int v){ struct ev e={0,0,t,c,v}; write(f,&e,16); }
static void op(void){ if(e0<0) e0=open("/tmp/ev0",O_RDWR|O_NONBLOCK); if(e1<0) e1=open("/tmp/ev1",O_RDWR|O_NONBLOCK); }
static void uraw(char*m){ int s=socket(AF_NETLINK,SOCK_DGRAM,15); struct sockaddr_nl a={AF_NETLINK}; bind(s,(void*)&a,sizeof a); a.nl_groups=1; int n=strlen(m); for(int k=0;k<n;k++) if(m[k]=='|') m[k]=0; sendto(s,m,n,0,(void*)&a,sizeof a); close(s); }
static void uev(const char*act){ int s=socket(AF_NETLINK,SOCK_DGRAM,15); struct sockaddr_nl a={AF_NETLINK}; bind(s,(void*)&a,sizeof a); a.nl_groups=1; char m[700]; const char*P="/devices/platform/jzmmc_v1.2.0/mmc_host/mmc0/mmc0:0001/block/mmcblk0";
    for(int i=0;i<2;i++){ int n=snprintf(m,700,"%s@%s%s|ACTION=%s|DEVPATH=%s%s|SUBSYSTEM=block|MAJOR=179|MINOR=0|DEVNAME=mmcblk0%s|DEVTYPE=%s|SEQNUM=900|",act,P,i?"":"/mmcblk0p1",act,P,i?"":"/mmcblk0p1",i?"":"p1",i?"disk":"partition"); for(int k=0;k<n;k++) if(m[k]=='|') m[k]=0; sendto(s,m,n,0,(void*)&a,sizeof a); usleep(20000); } close(s); }
int main(int c,char**v){ if(c>1){ op(); for(;;) pause(); }
     int t=-1; mkdir("/dev",0755); 
    t=9; if(t<0) perror("AGENT tty"); else fprintf(stderr,"AGENT ok\n"); struct termios o; tcgetattr(t,&o); cfmakeraw(&o); tcsetattr(t,TCSANOW,&o); FILE*r=fdopen(t,"r"),*w=fdopen(dup(t),"w"); char l[4000];
    
    fprintf(w,"READY\n"); fflush(w);
    while(fgets(l,4000,r)){ int a=0,b=0; op(); l[strcspn(l,"\r\n")]=0;
        if(l[0]=='d'){ sscanf(l+1,"%d %d",&a,&b); ev(e0,3,53,a); ev(e0,3,54,b); ev(e0,0,2,0); ev(e0,0,0,0); }
        else if(l[0]=='u'){ ev(e0,1,330,0); ev(e0,0,2,0); ev(e0,0,0,0); }
        else if(l[0]=='k'){ sscanf(l+1,"%d %d",&a,&b); ev(e1,1,a,b); ev(e1,0,0,0); }
        else if(l[0]=='e') uev(l+2); else if(l[0]=='n') uraw(l+2);
        else if(l[0]=='s'){ sscanf(l+1,"%d",&a); int f=open("/tmp/fb.raw",O_RDONLY),d=open("/dev/vdb",O_WRONLY); int n=0; if(d<0){ int M=0,m=0; FILE*q=fopen("/sys/block/vdb/dev","r"); if(q){ fscanf(q,"%d:%d",&M,&m); fclose(q); } mknod("/tmp/vdb",S_IFBLK|0600,makedev(M,m)); d=open("/tmp/vdb",O_WRONLY); }
            lseek(d,(off_t)a*1400832,0); static char b4[4096]; int k; while((k=read(f,b4,4096))>0){ write(d,b4,k); n+=k; }
            /* which half is on the glass */ int g=0,h=0; FILE*q=fopen("/tmp/flip.log","r"); if(q){ char z[64]; int c2=0; while(fgets(z,64,q)){ if(z[0]=='G') c2^=1; if(z[0]=='F'){ h=c2; g++; } } fclose(q); } fsync(d); close(d); close(f); fprintf(w,"%d %d %d\n",n,h,g); }
        else if(l[0]=='x'){ FILE*p=popen(l+2,"r"); char z[512]; int e=1; while(p&&fgets(z,512,p)){ fputs(z,w); e=z[strlen(z)-1]==10; } if(!e) fputs("\n",w); if(p) pclose(p); }
        fprintf(w,"OK\n"); fflush(w); } return 0; }
