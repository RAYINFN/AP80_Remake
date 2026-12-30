#include <signal.h>
#include <unistd.h>
int main(int c,char**v){ if(fork()) return 0; setsid(); if(fork()) _exit(0); for(int i=1;i<32;i++) signal(i,SIG_DFL); sigset_t m; sigemptyset(&m); sigprocmask(SIG_SETMASK,&m,0); for(int i=0;i<256;i++) close(i); open("/dev/null",2); dup(0); dup(0); execv(v[1],v+1); }
