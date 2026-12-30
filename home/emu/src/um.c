extern long syscall(long,...); extern int snprintf(char*,unsigned long,const char*,...);
int umount2(const char*p,int f){ char b[128]; int k=snprintf(b,128,"FAKE umount2 %s flags %d\n",p,f); syscall(4004,2,b,k); return 0; }
int mount(const char*a,const char*p,const char*t,unsigned long f,const void*d){ char b[128]; int k=snprintf(b,128,"FAKE mount %s\n",p); syscall(4004,2,b,k); return 0; }
