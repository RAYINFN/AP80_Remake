extern struct pcmset{ int rate,per,n,buf; } pset;
int ctl_open(void); int ctl_get(const char*); int ctl_set(const char*,int v); int ctl_max(const char*); void ctl_list(FILE*);
int pcm_open(int rate,int period); void pcm_close(void); int pcm_ready(void); int pcm_write(const int32_t*,int frames); int pcm_delay(void); int pcm_pause(int on); void pcm_reset(void); void pcm_flush(void); int pcm_rates(int*ok,const int*r,int n);
