/* test only: hold LOCAL REMOTE SECS: a link kept open by an SDP channel, like a phone does */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
struct l2{ unsigned short fam,psm; unsigned char ba[6]; unsigned short cid; unsigned char type; };
static void p(const char*s,unsigned char*b){ unsigned a[6]; sscanf(s,"%x:%x:%x:%x:%x:%x",a+5,a+4,a+3,a+2,a+1,a); for(int i=0;i<6;i++) b[i]=a[i]; }
int main(int c,char**v){ int f=socket(31,SOCK_SEQPACKET,0); struct l2 a={31}; p(v[1],a.ba); bind(f,(void*)&a,14); a.psm=1; p(v[2],a.ba); int r=connect(f,(void*)&a,14); perror("hold"); fflush(0); alarm(atoi(v[3])); char b[600]; r=recv(f,b,600,0); printf("hold ended %d\n",r); return 0; }
