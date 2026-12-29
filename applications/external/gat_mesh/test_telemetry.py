from pathlib import Path
import tempfile, subprocess

source = r"""
#include <assert.h>
#define HISTORY_HOST_TEST
#include "history.h"
#include "meshcore.h"
static Radio r;
static MC m;
static uint8_t tx[160], saved[HistoryMax];
static void inject(uint8_t *p, size_t n, uint32_t now) {
    mc_feed(&m,&r,'>',now); mc_feed(&m,&r,n,now); mc_feed(&m,&r,0,now);
    for(unsigned i=0;i<n;i++) mc_feed(&m,&r,p[i],now+i);
}
static void history(void) {
    size_t n=history_pack(&r,2,saved,0);
    assert(!memcmp(saved,r.mc_identity?"MCH2":"MTH3",4));
    assert(history_unpack(&r,saved,n) && recent(&r,0)->received_at==1700000010);
}
int main(void) {
    r.self=1; r.ready=true; r.wall_clock=1700000010;
    uint8_t node[]={34,9,8,2,45,0,241,83,101,72,0};
    decode(&r,(Slice){node,sizeof node});
    assert(r.nodes[0].heard==1700000000 && r.nodes[0].path==1);
    uint8_t pkt[]={13,2,0,0,0,21,1,0,0,0,34,5,8,1,18,1,'a',61,1,241,83,101};
    packet(&r,(Slice){pkt,sizeof pkt}); assert(r.nodes[0].heard==1700000001);history();
    r.count=r.total=0;r.mc_identity=m.self;m.self[0]=1;m.detected=true;
    uint8_t p[148]={0x8a,42};p[33]=4;p[35]=255;mc_put(p+132,1700000000);
    inject(p,sizeof p,10);assert(mc_poll(&m,&r,tx,180)==36);p[0]=3;inject(p,sizeof p,181);
    Contact *c=&r.nodes[0];assert(c->advert_rx==r.wall_clock && c->heard==1700000000 && c->kind==4);
    m.wait=McSync;uint8_t dm[]={7,42,0,0,0,0,0,0,0,1,2,3,4,'a'};
    inject(dm,sizeof dm,400);history();assert(recent(&r,0)->peer_key[0]==42);
    m.ambiguous[0]=true;assert(!mc_telemetry(&m,&r,tx,500,c));m.ambiguous[0]=false;
    assert(mc_telemetry(&m,&r,tx,500,c)==41 && tx[1]==38 && tx[3]==50 && !memcmp(tx+4,p+1,32));
    assert(tx[36]==3 && !mc_word(tx+37));
    uint8_t sent[]={6,1,33,0,0,0,0xe8,3,0,0};inject(sent,10,520);
    Telemetry *t=&m.telemetry;assert(t->state==TelemWaiting && !mc_telemetry(&m,&r,tx,540,c));
    m.wait=McSync;
    uint8_t reply[30]={0x8c,0,34,0,0,0,1,116,1,144,2,103,255,249,3,104,127,
                       4,136,255,255,254,0,0,123,0,1,0};
    inject(reply,sizeof reply,550);assert(t->state==TelemWaiting);
    reply[2]=33;inject(reply,sizeof reply,600);
    assert(m.wait==McSync && t->state==TelemReady && t->count==6);
    assert(t->rows[0].value==400 && t->rows[1].value==-7 && t->rows[2].value==127);
    assert(t->rows[3].value==-2 && t->rows[4].value==123 && t->rows[5].value==256);
    telemetry_decode(t,reply+6,21);assert(t->state==TelemInvalid);
    uint8_t bad[]={1,250};telemetry_decode(t,bad,2);assert(t->state==TelemUnsupported);
    m.wait=McIdle;assert(mc_telemetry(&m,&r,tx,700,c));uint8_t err[]={1,2};inject(err,2,701);
    assert(t->state==TelemRejected);assert(mc_telemetry(&m,&r,tx,800,c));inject(sent,10,801);
    mc_poll(&m,&r,tx,6900);assert(t->state==TelemTimeout);inject(reply,sizeof reply,7000);
    assert(t->state==TelemTimeout);uint8_t pause[]={0xf1};inject(pause,1,7100);assert(t->state==TelemNone);
    puts("PASS: MT/MC time and history, advert, tagged telemetry, padding, GPS, timeout, busy and BLE");
}
"""
source = source.replace(
    '#include "history.h"',
    Path(__file__)
    .with_name("history.h")
    .read_text()
    .split("static void history_io")[0]
    .replace("#pragma once", ""),
)
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "test"
    subprocess.run(
        [
            "cc",
            "-fsanitize=address,undefined",
            "-I",
            str(Path(__file__).resolve().parent),
            "-x",
            "c",
            "-",
            "-o",
            str(exe),
        ],
        input=source.encode(),
        check=True,
    )
    subprocess.run([exe], check=True)
