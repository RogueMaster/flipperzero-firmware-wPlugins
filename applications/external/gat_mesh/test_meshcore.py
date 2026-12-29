"""Offline byte-level tests against the Companion v14 frame layout, without radio access."""

import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent
source = r"""
#include <assert.h>
#include "meshcore.h"
static MC m;
static Radio r;
static uint32_t now=40000;
static uint8_t out[MC_TX_CAP], alice[148], bob[148];
static uint8_t ok[]={0}, err[]={1,2}, empty[]={10}, waiting[]={0x83};
static void rx(const uint8_t *p,size_t n){
    mc_feed(&m,&r,'>',now);mc_feed(&m,&r,n,now);mc_feed(&m,&r,n>>8,now);
    for(size_t i=0;i<n;i++)mc_feed(&m,&r,p[i],now);
}
#define feed_frame(p) rx(p,sizeof(p))
static void expect(size_t n,int cmd){
    assert(n>=4 && n<=sizeof(out) && out[0]=='<' && out[1]==n-3 && !out[2] && out[3]==cmd);
}
static void poll_cmd(int cmd){expect(mc_poll(&m,&r,out,now),cmd);}
static void idle(void){assert(!mc_poll(&m,&r,out,now));}
static void boot(void){
    expect(mc_start(&m,&r,out,now),22);assert(!m.detected && !r.self && !r.count && out[4]==14);
    const uint8_t noise[]={9,'>',0,0,'>',0xff,0xff,'>',0,1,7};
    for(size_t i=0;i<sizeof(noise);i++)mc_feed(&m,&r,noise[i],now);
    now+=600;
    uint8_t info[82]={13,14,80,32,0x51,[80]=1};
    rx(info,7);assert(!m.detected);feed_frame(info);assert(m.detected && r.buf[4]==0);
    poll_cmd(1);assert(!memcmp(out+11,"MeshTalk",8));
    uint8_t self[62]={5,1,22,22,33};feed_frame(self);assert(r.self && m.self[0]==33 && !r.ready);
    poll_cmd(5);uint8_t clock[]={9,0,0,0,0};feed_frame(clock);poll_cmd(4);
    uint8_t start[]={2,2,0,0,0}, end[]={4,1,0,0,0};feed_frame(start);
    for(unsigned i=0;i<sizeof(alice);i++)alice[i]=i;
    alice[0]=3;alice[34]=0x1e;alice[35]=0xff;memcpy(alice+100,"Alice",6);
    memcpy(bob,alice,sizeof(bob));bob[6]=7;memcpy(bob+100,"Bob",4);
    feed_frame(alice);feed_frame(bob);feed_frame(end);
    assert(r.count==2 && !strcmp(r.nodes[0].name,"Alice") && !strcmp(r.nodes[1].name,"Bob"));
    assert(!memcmp(m.keys[0],alice+1,32) && !memcmp(m.keys[1],bob+1,32));
    for(unsigned i=0;i<32;i++){
        poll_cmd(31);assert(out[4]==i);
        uint8_t chan[50]={18,i};chan[34]=42;
        if(i==0)memcpy(chan+2,"Public",7);
        if(i==31)memcpy(chan+2,"End",4);
        if(i==10)feed_frame(err);else feed_frame(chan);
        assert(r.buf[34]==0);
    }
    assert(r.ready && !m.failed && m.channels==0x80000001u && !strcmp(m.names[31],"End"));
    poll_cmd(10);feed_frame(empty);idle();
}
static void clock_test(void){
    const uint32_t utc=1798376411, local=utc+28800;
    uint8_t t[5]={9};
    const uint32_t cases[][2]={{local,utc+100},{local,utc-3},{local,utc},
                               {0,utc},{UINT32_MAX,utc},{local,utc+28800},
                               {1700000000,1700000000-28890},{2200000000,2200000000-28890}};
    for(size_t i=0;i<sizeof(cases)/sizeof(*cases);i++){
        mc_start(&m,&r,out,now);m.zone=81;m.detected=true;m.wait=McReadTime;r.wall_clock=cases[i][0];
        mc_put(t+1,cases[i][1]);feed_frame(t);poll_cmd(4);
    }
    for(unsigned i=0;i<6;i++){
        mc_start(&m,&r,out,now);m.zone=81;m.detected=true;m.wait=McReadTime;r.wall_clock=local;
        m.clock_status="Check RTC";mc_put(t+1,i==5?utc-86400:i==4?0:utc-5318);
        if(i==0){now+=3100;poll_cmd(4);continue;}
        feed_frame(t);
        if(i==1){now+=2000;poll_cmd(4);continue;}
        poll_cmd(6);assert(out[1]==5 && mc_word(out+4)==utc);
        if(i==2)feed_frame(err);
        else if(i==3)now+=3100;
        else{
            feed_frame(ok);poll_cmd(5);mc_put(t+1,i==4?utc-1:utc+1);feed_frame(t);
        }
        poll_cmd(4);assert(!m.failed && !strcmp(m.clock_status,i==5?"RTC synced":"Check RTC"));
    }
    boot();r.wall_clock=local;
    assert(mc_check_clock(&m,&r,false));poll_cmd(5);mc_put(t+1,0);feed_frame(t);idle();
    assert(!strcmp(m.clock_status,"RTC off"));
    m.zone=27;r.wall_clock=utc-19800;assert(mc_check_clock(&m,&r,false));poll_cmd(5);
    mc_put(t+1,utc);feed_frame(t);idle();assert(!strcmp(m.clock_status,"RTC OK"));
    m.zone=81;r.wall_clock=local;
    assert(mc_check_clock(&m,&r,true));poll_cmd(5);assert(!mc_check_clock(&m,&r,false));
    mc_put(t+1,utc-90);feed_frame(t);idle();
    assert(m.clock_sample && m.clock_local==local && m.clock_radio==utc-90);
    assert(mc_check_clock(&m,&r,false));poll_cmd(5);feed_frame(t);poll_cmd(6);
    assert(mc_word(out+4)==utc);feed_frame(ok);poll_cmd(5);mc_put(t+1,utc);feed_frame(t);idle();
    assert(!strcmp(m.clock_status,"RTC synced") && m.clock_radio==utc);
    assert(mc_check_clock(&m,&r,false));poll_cmd(5);mc_put(t+1,utc+10);feed_frame(t);idle();
    assert(!strcmp(m.clock_status,"Check RTC"));
    assert(mc_check_clock(&m,&r,true));poll_cmd(5);now+=3100;poll_cmd(10);feed_frame(empty);idle();
    assert(!m.clock_sample && r.ready && !m.failed);m.paused=true;assert(!mc_check_clock(&m,&r,false));
    puts("PASS: read-only RTC page, manual sync, no rollback, no contact reload, timeout and busy");
    puts("PASS: UTC+8, forward-only clock correction after power-off, verification and fallback");
}
static void radio_test(void){
    clock_test();boot();assert(m.repeat_known && m.repeat);
    uint8_t self[58]={5,1,22,22,33};
    mc_put(self+48,869495);mc_put(self+52,62500);self[56]=8;self[57]=5;
    #define set_radio() mc_set_radio(&m,&r,out,now,869495,62500,8,5)
    assert(!mc_set_radio(&m,&r,out,now,149999,62500,8,5) && m.result==-1);
    assert(!mc_set_radio(&m,&r,out,now,869495,500001,8,5));
    assert(!mc_set_radio(&m,&r,out,now,869495,62500,13,5));
    assert(!mc_set_radio(&m,&r,out,now,869495,62500,8,4));
    expect(set_radio(),11);assert(!m.result && out[1]==12 && out[14]==1 && !memcmp(out+4,self+48,10));
    feed_frame(self);assert(!m.result && !m.sf);feed_frame(ok);assert(!m.result && !set_radio());
    poll_cmd(1);assert(!memcmp(out+11,"MeshTalk",8));feed_frame(waiting);feed_frame(self);
    assert(m.result==1 && m.frequency_khz==869495 && m.bandwidth_hz==62500 && m.sf==8 && m.cr==5);
    assert(r.ready && r.count==2 && m.channels==0x80000001u);poll_cmd(10);feed_frame(empty);idle();
    m.repeat=false;expect(set_radio(),11);assert(!out[14]);feed_frame(err);assert(m.result==-1);idle();
    for(unsigned i=48;i<58;i++){
        expect(set_radio(),11);feed_frame(ok);poll_cmd(1);self[i]^=1;feed_frame(self);self[i]^=1;
        assert(m.result==-1 && r.ready);idle();
    }
    expect(set_radio(),11);now+=3100;poll_cmd(10);assert(m.result==-1);feed_frame(empty);
    expect(set_radio(),11);feed_frame(ok);poll_cmd(1);now+=3100;poll_cmd(10);assert(m.result==-1);feed_frame(empty);
    m.repeat_known=false;assert(!set_radio() && m.result==-1);
    m.version=8;expect(set_radio(),11);assert(out[1]==11);feed_frame(ok);poll_cmd(1);
    self[4]++;feed_frame(self);assert(m.result==-1 && !r.ready && m.failed && m.self[0]==33);
    #undef set_radio
    puts("PASS: radio limits, repeat preservation, ACK + self verification, rejection, timeout, wrong device");
}
static void permissions_test(void){
    boot();
    uint8_t self[58]={5,1,22,22,33,[44]=2,[45]=1,[46]=0x19,[47]=0x83};
    m.manual_contacts=0x83;
    #define perms(id,v,l) mc_permissions(&m,&r,out,now,id,v,l)
    assert(!perms(0,3,1) && !perms(0,12,1) && !perms(0,48,1) && !perms(0,0,2));
    expect(perms(0,0x19,1),38);
    assert(out[1]==4 && out[4]==0x83 && out[5]==0x19 && out[6]==1);
    feed_frame(ok);assert(!m.result);poll_cmd(1);feed_frame(self);
    assert(m.result==1 && m.telemetry_modes==0x19 && m.advert_location==1);
    expect(perms(0,0,0),38);feed_frame(ok);poll_cmd(1);feed_frame(self);
    assert(m.result==-1 && m.telemetry_modes==0x19);
    uint32_t a=r.nodes[0].id;
    assert(!perms(a,8,0));m.ambiguous[0]=true;assert(!perms(a,0,0));m.ambiguous[0]=false;
    expect(perms(a,5,0),30);feed_frame(bob);idle();
    alice[34]=0xff;feed_frame(alice);poll_cmd(9);
    assert(out[1]==144 && out[37]==0xfb && !memcmp(out+4,alice+1,33));
    assert(!memcmp(out+38,alice+35,109));
    feed_frame(ok);assert(!m.result);poll_cmd(30);assert(!memcmp(out+4,alice+1,32));
    alice[34]=0xfb;feed_frame(alice);assert(m.result==1 && r.nodes[0].favorite && m.grants[0]==5);
    expect(perms(a,0,0),30);feed_frame(alice);poll_cmd(9);feed_frame(ok);poll_cmd(30);
    feed_frame(alice);assert(m.result==-1 && m.grants[0]==5);
    expect(perms(a,3,0),30);feed_frame(alice);uint8_t busy[]={0xf1};feed_frame(busy);idle();
    assert(!perms(0,0,0) && !r.ready && m.result==-1);
    #undef perms
    puts("PASS: telemetry permissions, readback, flag preservation, identity and interruption");
}
int main(void){
    permissions_test();
    radio_test();
    boot();uint32_t a=r.nodes[0].id,b=r.nodes[1].id;assert(a!=b);
    printf("PASS: startup, contacts, 32 channels, framing recovery (MC %zu bytes)\n",sizeof(m));
    feed_frame(waiting);poll_cmd(10);
    uint8_t dm[]={16,12,0,0,1,2,3,4,5,6,255,0,1,0,0,0,'O','K'};
    feed_frame(dm);assert(r.total==1 && recent(&r,0)->unseen && recent(&r,0)->peer==a);
    assert(!memcmp(recent(&r,0)->peer_key,alice+1,32));
    poll_cmd(10);dm[4]=99;feed_frame(dm);dm[4]=1;assert(r.total==1);
    poll_cmd(10);dm[1]++;dm[10]=1;feed_frame(dm);assert(r.total==1);
    uint8_t group[]={17,0,0,0,31,255,0,9,0,0,0,'A',':',' ','x'};
    poll_cmd(10);feed_frame(group);assert(!strcmp(recent(&r,0)->text,"A: x") && recent(&r,0)->channel==31);
    uint8_t legacy[]={7,1,2,3,4,5,7,255,2,5,0,0,0,1,2,3,4,'H','i'};
    poll_cmd(10);feed_frame(legacy);assert(recent(&r,0)->peer==b && !strcmp(recent(&r,0)->text,"Hi"));
    uint8_t legacy_group[]={8,0,0,0,4,0,0,0,'a'};
    poll_cmd(10);feed_frame(legacy_group);assert(r.total==4 && !recent(&r,0)->direct);
    poll_cmd(10);rx(dm,3);poll_cmd(10);feed_frame(empty);idle();assert(r.total==4);
    puts("PASS: v3 and legacy DM/channel, signed room message, deduplication and queue drain");
    assert(!mc_send(&m,&r,out,now,100,1,BROADCAST,3,"bad"));
    expect(mc_send(&m,&r,out,now,100,1,BROADCAST,31,"test"),3);
    assert(out[5]==31 && mc_word(out+6)==100 && !memcmp(out+10,"test",4));
    assert(!mc_advert(&m,&r,out,now));feed_frame(ok);assert(recent(&r,0)->status==Accepted);
    expect(mc_send(&m,&r,out,now,100,2,a,0,"Hi"),2);
    assert(!memcmp(out+10,alice+1,6) && mc_word(out+6)==101 && !memcmp(out+16,"Hi",2));
    feed_frame(ok);assert(recent(&r,0)->status==Submitted);
    uint8_t sent[]={6,1,3,2,1,0,0xe8,3,0,0};feed_frame(sent);assert(recent(&r,0)->status==Accepted);
    assert(!memcmp(recent(&r,0)->peer_key,alice+1,32));
    // Simulate compacting the message ring when older conversations are cleared.
    r.messages[1]=*recent(&r,1);r.messages[2]=*recent(&r,0);r.total=2;r.newest=2;
    now+=1100;idle();assert(recent(&r,0)->status==NoAck && recent(&r,1)->status==Accepted);
    uint8_t ack[]={0x82,3,2,1,9,1,0,0,0};feed_frame(ack);assert(recent(&r,0)->status==NoAck);
    ack[4]=0;feed_frame(ack);feed_frame(ack);assert(recent(&r,0)->status==Ack);
    expect(mc_send(&m,&r,out,now,200,3,a,0,"test"),2);feed_frame(err);assert(recent(&r,0)->status==Rejected);
    expect(mc_send(&m,&r,out,now,201,4,b,0,"test"),2);now+=3100;poll_cmd(10);
    assert(recent(&r,0)->status==Unknown);feed_frame(sent);feed_frame(empty);idle();
    puts("PASS: send, rejection, direct ACK, late ACK, unknown on timeout, no automatic resend");
    expect(mc_manage(&m,&r,out,now,a,FavoriteNode),30);assert(!memcmp(out+4,alice+1,32));
    feed_frame(bob);idle();feed_frame(alice);poll_cmd(9);assert(out[1]==144);
    for(unsigned i=1;i<144;i++)assert(out[i+3]==(i==34?0x1f:alice[i]));
    assert(!r.nodes[0].favorite);feed_frame(ok);assert(r.nodes[0].favorite && m.result==1);
    expect(mc_manage(&m,&r,out,now,a,UnfavoriteNode),30);feed_frame(alice);poll_cmd(9);feed_frame(err);
    assert(r.nodes[0].favorite && m.result==-1);
    expect(mc_advert(&m,&r,out,now),7);assert(out[4]==0);feed_frame(ok);assert(m.result==1);
    expect(mc_manage(&m,&r,out,now,a,RemoveNode),15);assert(!memcmp(out+4,alice+1,32));feed_frame(ok);
    assert(r.count==1 && r.nodes[0].id==b && !memcmp(m.keys[0],bob+1,32));
    alice[0]=0x8a;feed_frame(alice);poll_cmd(30);assert(r.count==1);alice[0]=3;feed_frame(alice);assert(r.count==2);
    alice[0]=0x8a;alice[10]++;feed_frame(alice);poll_cmd(30);alice[0]=3;feed_frame(alice);
    assert(!mc_send(&m,&r,out,now,222,5,a,0,"ambiguous"));
    puts("PASS: favorite preserves route and permissions, deletion, Advert, ambiguous prefix guard");
    now+=15000;poll_cmd(10);feed_frame(empty);assert(r.ready);
    now+=15000;poll_cmd(10);now+=3100;poll_cmd(10);now+=3100;poll_cmd(10);now+=3100;idle();
    assert(m.failed && !r.ready && !mc_advert(&m,&r,out,now));
    now=UINT32_MAX-500;expect(mc_start(&m,&r,out,now),22);now+=2000;idle();assert(m.failed && !m.detected);
    puts("PASS: keepalive, disconnect, offline guards, tick rollover");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as directory:
    exe = str(Path(directory) / "test_meshcore")
    flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function"]
    if os.getenv("SANITIZE"):
        flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    subprocess.run(
        ["cc", *flags, "-I", str(root), "-x", "c", "-", "-o", exe],
        input=source.encode(),
        check=True,
        cwd=directory,
    )
    subprocess.run([exe], check=True, cwd=directory)
