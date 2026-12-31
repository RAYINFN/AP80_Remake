/* Exercise the service commands without a controller or a DAC.
 * Run in an isolated test environment with apbt stopped. */
#include <assert.h>
#define main apbt_main
#include "../apbt/apbt.c"
#undef main

static struct dev peer;
static int drops;
int __wrap_mg_devs(struct dev *out,int max){
    assert(max>0);
    *out=peer;
    return 1;
}
void __wrap_mg_drop(const u8 *addr){
    assert(!memcmp(addr,peer.ba,6));
    drops++;
}
static void check_state(int flags,int busy){
    st_file();
    FILE *f=fopen("/tmp/bt_state","r");
    assert(f);
    char buf[256];
    for(int i=0;i<3;i++) assert(fgets(buf,sizeof buf,f));
    int actual,status;
    assert(sscanf(buf,"%*s %d %d",&actual,&status)==2);
    assert(actual==flags&&status==busy);
    fclose(f);
}
int main(void){
    assert(access("/tmp/bt_state",F_OK)!=0);
    assert(access("/tmp/bt_state.new",F_OK)!=0);
    peer.conn=peer.paired=1;
    peer.cls=4<<8;
    assert(ba_in("11:22:33:44:55:66",peer.ba));
    memcpy(A.ba,peer.ba,6);
    A.sig=dup(STDOUT_FILENO);
    assert(A.sig>=0);
    A.st=OPEN;
    A.src=1;
    check_state(7,BZ_NO);
    command("disconnect 11:22:33:44:55:66");
    assert(A.sig==-1&&drops==1);
    check_state(5,BZ_DIS);
    ini_tick();
    assert(I.st==I_NO&&drops==1);
    assert(!disconnecting((u8[6]){0}));
    peer.conn=0;
    check_state(1,BZ_NO);
    peer.conn=1;
    check_state(5,BZ_DIS);
    manual.until=now()-1;
    check_state(5,BZ_NO);
    manual.until=now()+8;
    A.sig=dup(STDOUT_FILENO);
    A.st=OPEN;
    command("connect 11:22:33:44:55:66");
    assert(!disconnecting(peer.ba));
    check_state(7,BZ_NO);
    close(A.sig);
    unlink("/tmp/bt_state");
    puts("OK: manual disconnect, delayed ACL close, reconnect guard and explicit connect");
}
