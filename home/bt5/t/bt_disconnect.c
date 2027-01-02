/* Replay management packets without a Bluetooth controller.
 * mmcc -static -O2 -pthread bt5/t/bt_disconnect.c -o /tmp/test-disconnect
 * qemu-mipsel /tmp/test-disconnect
 */
#include <assert.h>
#include "../apbt/mgmt.c"

int verbose;
void say(const char *fmt, ...){ (void)fmt; }

static const u8 phone[6]={1,2,3,4,5,6}, other[6]={7,8,9,10,11,12};

/* Run the service's actual management reader up to EOF after each packet. */
static void event(int kind,const u8 *data,int length){
    int pair[2];
    assert(socketpair(AF_UNIX,SOCK_SEQPACKET,0,pair)==0);
    ms=pair[0];
    u8 packet[32];
    struct hd h={kind,ix,length};
    memcpy(packet,&h,sizeof h);
    memcpy(packet+sizeof h,data,length);
    int n=sizeof h+length;
    assert(write(pair[1],packet,n)==n);
    close(pair[1]);
    rd(NULL);
    close(ms);
    ms=-1;
}

static void connected(void){
    u8 data[13]={0};
    memcpy(data,phone,6);
    event(0xb,data,sizeof data);
}
static void check(int up){
    struct dev v;
    assert(mg_dev(phone,&v) && v.conn==up && v.paired && !v.busy);
    assert(mg_dev(other,&v) && v.conn && v.paired);
}
int main(void){
    dv_get(phone,1)->paired=1;
    struct dev *second=dv_get(other,1);
    second->paired=second->conn=1;
    connected();
    check(1);

    /* Local disconnect receives Command Complete, not Device Disconnected. */
    u8 reply[10]={0x14,0,0};
    memcpy(reply+3,phone,6);
    int gen=dev_gen;
    event(1,reply,sizeof reply);
    check(0);
    assert(dev_gen!=gen);
    event(0xc,reply+3,7); /* duplicate notification */
    check(0);

    connected();
    event(2,reply,sizeof reply); /* Command Status is not completion */
    event(1,reply,9);             /* truncated address */
    reply[0]=0x15;
    event(1,reply,sizeof reply);  /* different command */
    reply[0]=0x14;
    reply[2]=0x0a;                /* busy, keep the real connection */
    event(1,reply,sizeof reply);
    check(1);
    reply[2]=2;                   /* already disconnected */
    event(1,reply,sizeof reply);
    check(0);
    connected();
    check(1);
    event(0xc,reply+3,7);         /* remote disconnect */
    check(0);
    puts("OK: local and remote disconnect, duplicates, failures and reconnect");
}
