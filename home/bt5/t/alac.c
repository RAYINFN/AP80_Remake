/* Run the real scanner's metadata path without reading or writing /data. */
#include "../apd/scan.c"
#include <assert.h>

int main(int argc,char **argv){
    assert(argc==5);
    const char *path=argv[1], *err;
    int rate=atoi(argv[2]), bits=atoi(argv[3]), channels=atoi(argv[4]);
    S=malloc(sc=65536);
    assert(S);
    S[0]=0;
    sn=1;
    av_log_set_level(AV_LOG_QUIET);
    struct librec rec={0};
    assert(kind_of(path)==1 && needs_probe(&rec,path));
    assert(!needs_probe(&rec,"cached.flac"));
    assert(tags(path,&rec)==0 && !needs_probe(&rec,path));
    assert(rec.rate==rate && rec.ch==channels);
    struct dec *d=dec_open(path,&err);
    if(!d) fprintf(stderr,"%s: %s\n",path,err);
    assert(d);
    const struct decinfo *info=dec_info(d);
    assert(info->rate==rate && info->ch==channels);
    if(!bits){
        assert(rec.kind==LIB_AAC && !strcmp(info->kind,"AAC"));
        dec_close(d);
        return 0;
    }
    assert(rec.kind==LIB_ALAC && !strcmp(info->kind,"ALAC"));
    assert(rec.bits==bits && info->bits==bits);
    int32_t pcm[2*997];
    int n;
    while((n=dec_read(d,pcm,997,0))>0)
        assert(fwrite(pcm,8,n,stdout)==(size_t)n);
    /* Seek backwards after EOF, including an offset within a packet. */
    int offsets[]={4379,0};
    for(unsigned i=0;i<sizeof offsets/sizeof *offsets;i++){
        assert(dec_seek(d,offsets[i])==0);
        assert(dec_read(d,pcm,997,0)==997);
        assert(fwrite(pcm,8,997,stdout)==997);
    }
    dec_close(d);
    return 0;
}
