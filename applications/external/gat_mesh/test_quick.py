"""Exercise the app's input handler with a simulated radio and temporary SD card."""

from pathlib import Path
import tempfile, subprocess, os

root = Path(__file__).resolve().parent
app = (root / "gat_mesh.c").read_text()


def part(start, end):
    return app[app.index(start) : app.index(end, app.index(start))]


stubs = r"""
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include "mesh_proto.h"
#include "meshcore.h"
#define APP_DATA_PATH(s) s
#define furi_record_open(x) NULL
#define furi_record_close(x) ((void)0)
#define storage_common_mkdir(s,p) ((void)0)
#define storage_file_get_error(f) errno
#define FSE_NOT_EXIST ENOENT
#define FSE_OK 0
#define FSAM_WRITE 1
#define FSAM_READ 0
#define FSOM_CREATE_ALWAYS 1
#define FSOM_OPEN_EXISTING 0
typedef int Storage;
typedef FILE *File;
static File stream;
static bool fail;
#define storage_file_alloc(s) (&stream)
#define storage_file_free(f) ((void)0)
#define storage_common_rename(s,a,b) (fail?-1:rename(a,b))
static bool storage_file_open(File *f,const char *path,int write,int mode){
    *f=fopen(path,write?"wb":"rb");return *f!=NULL;
}
static bool storage_file_close(File *f){int err=*f?fclose(*f):0;*f=NULL;return !err;}
static long storage_file_size(File *f){fseek(*f,0,SEEK_END);long n=ftell(*f);rewind(*f);return n;}
#define storage_file_write(f,p,n) (fail?0:fwrite(p,1,n,*f))
#define storage_file_sync(f) (fflush(*f)==0)
#define storage_file_read(f,p,n) fread(p,1,n,*f)
#include "quick.h"
#include "history.h"
typedef int NotificationApp,ViewDispatcher,TextInput,FuriHalSerialHandle,FuriStreamBuffer;
typedef struct {bool gauge_is_ok; uint8_t charge;} PowerInfo;
typedef PowerInfo Power;
#define power_get_info(power,info) (*(info)=*(power))
typedef void View;
typedef struct {int key,type;} InputEvent;
enum {InputKeyOk,InputKeyUp,InputKeyDown,InputKeyLeft,InputKeyRight,InputKeyBack,InputTypeShort,InputTypeLong,InputTypeRepeat};
#define view_get_model(v) (v)
#define view_commit_model(...)
typedef int Popup;
static unsigned current_view;
static const char *popup_status;
#define view_dispatcher_switch_to_view(v,id) (current_view=(id))
#define popup_set_header(p,s,...) (popup_status=(s))
#define popup_set_text(...)
#define text_input_reset(...)
#define text_input_set_header_text(...)
#define text_input_set_result_callback(...)
#define furi_hal_random_get() 13
static uint32_t clock_ms=123;
#define furi_get_tick() clock_ms
#define furi_delay_ms(x) (clock_ms+=(x))
static unsigned flushed,stopped;
#define furi_hal_serial_tx_wait_complete(h) (flushed++)
#define furi_hal_serial_async_rx_stop(h) (stopped++)
#define furi_ms_to_ticks(x) (x)
#define furi_hal_rtc_get_timestamp() 1700000000
static unsigned tones,last_tone;
typedef const int *NotificationSequence[];
static const int message_note_g5,message_note_c6,message_note_a5,message_note_e5,message_note_c5,
    message_delay_50,message_delay_100,message_sound_off;
static const NotificationSequence sequence_single_vibro={NULL},sequence_blink_blue_100={NULL};
#define notification_message(a,b) do {for(unsigned z=1;z<COUNT_OF(sounds);z++)if((b)==sounds[z].sequence){tones++;last_tone=z;}}while(0)
#define COUNT_OF(a) (sizeof(a)/sizeof(*(a)))
#define MIN(x,y) ((x)<(y)?(x):(y))
static unsigned tx;
static uint8_t sent[256],rx[8192];static size_t received,length;
static void furi_hal_serial_tx(void*u,const uint8_t*p,size_t n){assert(u && n<=sizeof(sent));memcpy(sent,p,n);length=n;tx++;}
#define furi_stream_buffer_reset(x) (received=0)
static size_t furi_stream_buffer_receive(void*f,uint8_t*b,size_t n,int t){
    if(received<n)n=received;memcpy(b,rx,n);received-=n;memmove(rx,rx+n,received);return n;
}
typedef struct {int end, icons, lines, buttons, thumb, height, dots, selected;} Canvas;
#define canvas_set_color(...)
#define canvas_draw_rbox(c,x,y,w,h,r) do{assert((x)+(w)<=123 && (y)>=13 && (y)+(h)<=64);(c)->selected++;}while(0)
#define elements_button_left(c,t) ((c)->buttons |= 1)
#define elements_button_center(c,t) ((c)->buttons |= 2)
#define elements_button_right(c,t) ((c)->buttons |= 4)
static int canvas_glyph_width(Canvas *c,char ch){return ch=='i'?2:6;}
static int canvas_string_width(Canvas *c,const char *s){int w=0;while(*s)w+=canvas_glyph_width(c,*s++);return w;}
static void icon(Canvas*c,int x,int y,int right){
    assert((y>=55 && y<=62)||(y>=37 && y<=44));
    assert(x>=c->end+2 && x>=114 && x<=122 && right>=114 && right<=122);
    c->icons++;
}
#define canvas_draw_dot(c,x,y) do{assert((x)==126 && (y)>=14 && (y)<=62);(c)->dots++;}while(0)
#define canvas_draw_box(c,x,y,w,h) do{if((x)==125){assert((w)==3 && (h)>=4);(c)->thumb=(y);(c)->height=(h);}else icon(c,x,y,x+w-1);}while(0)
#define canvas_draw_circle(c,x,y,r) icon(c,x-r,y,x+r)
#define canvas_draw_line(c,x,y,X,Y) do {if((c)->lines) icon(c,x,y,X); else assert((x)==57 && (y)>=28 && (y)<=32);} while(0)
#define canvas_draw_disc(...)
#define canvas_draw_rframe(...)
#define canvas_draw_str_aligned(...)
static const char *expected_right;
static void canvas_draw_str(Canvas*c,int x,int y,const char*s){
    if(x==3){
        assert(y>=21 && y<=62 && canvas_string_width(c,s)<=118);
        if(expected_right)assert(c->end>=9+canvas_string_width(c,s) && !strncmp(s,"* + ",4));
        c->lines++;
    }else if(expected_right){assert(!strcmp(s,expected_right) && x+canvas_string_width(c,s)==121);c->end=x;}
    else if(x==7){assert(*s);c->end=x+canvas_string_width(c,s);assert(c->end<=126);c->lines++;}
    else icon(c,x,y,x+5);
}
#define MESHTALK_HOST_NODE_STUB
#define MESHTALK_NO_RF_DRAW
#define canvas_set_font(c,font) ((void)0)
#define header(c,name,status) ((void)0)
#define compact_row(c,i,s,selected) assert((i)<3)
#define line(c,y,s,selected) assert((y)<50)
"""
tests = r"""
#define key(k,t) input(&(InputEvent){InputKey##k,InputType##t},&a)
#define ok() key(Ok,Short)
#define hold() key(Ok,Long)
#define down() key(Down,Short)
static void inject(App *app,const uint8_t *p,size_t n){
    assert(n+3<sizeof(rx));rx[0]='>';rx[1]=n;rx[2]=n>>8;memcpy(rx+3,p,n);
    received=n+3;clock_ms+=25;tick(app);
}
#define reply(p) inject(&a,p,sizeof(p))
static void pairing_test(void){
    Model m={.page=Settings,.section=2,.active=ModeMT,.linked=true};App a={.view=&m,.uart=(void*)1};
    m.r.self=7;m.r.ready=m.r.owner_valid=true;m.last=clock_ms;
    uint8_t cfg[]={42,10,58,8,8,1,16,1,24,0xc0,0xc4,7};
    decode(&m.r,(Slice){cfg,sizeof(cfg)});assert(m.r.ble.valid && m.r.ble.pin==123456);
    ok();down();down();down();ok();assert(m.page==Pairing && m.bt.step==BtList && !m.bt.reveal);
    unsigned before=tx;down();ok();assert(m.bt.reveal);clock_ms+=10001;tick(&a);assert(!m.bt.reveal);
    down();ok();down();assert(m.bt.edit==923456);back(&a);assert(m.bt.draft.pin==123456);
    ok();key(Up,Short);key(Right,Short);down();ok();assert(m.bt.draft.pin==213456);
    down();down();ok();ok();assert(tx==before && m.bt.step==BtList);
    ok();key(Right,Short);ok();assert(m.save==Applying && length==sent[3]+4);
    Slice req=field((Slice){sent+4,length-4},10).bytes,admin=field(field(req,34).bytes,18).bytes;
    Slice bt=field(field(admin,274).bytes,58).bytes;
    assert(field(req,21).num==7 && field(bt,8).num==1 && field(bt,16).num==1 && field(bt,24).num==213456);
    memcpy(cfg+4,bt.p,8);clock_ms+=6600;tick(&a);assert(!m.r.ble.valid && m.save==Verifying);
    decode(&m.r,(Slice){cfg,sizeof(cfg)});m.r.ready=m.r.owner_valid=true;tick(&a);assert(m.save==Saved);ok();
    assert(m.page==Settings);ok();down();down();down();ok();ok();key(Up,Short);key(Up,Short);ok();
    assert(!m.bt.draft.enabled && m.bt.draft.pin==123456);down();ok();key(Right,Short);ok();
    clock_ms+=6600;tick(&a);decode(&m.r,(Slice){cfg,sizeof(cfg)});m.r.ready=true;tick(&a);assert(m.save==Unconfirmed);
    puts("PASS: MT Bluetooth masking, draft, cancel, local config, reset, reboot, mismatch");
    m=(Model){.page=Settings,.section=2,.active=ModeMC,.mode=ModeMC,.preferred=ModeMC,.linked=true};
    m.mc.self[0]=55;m.mc.detected=m.r.ready=true;m.r.self=mc_id(m.mc.self,32);m.mc.polled=clock_ms;
    ok();down();down();ok();assert(m.page==Pairing && sent[3]==0xf3 && sent[1]==3);
    uint8_t pin[]={0xf3,0x41,1,1,0x40,0xe2,1,0};reply(pin);assert(m.bt.before.pin==123456);
    ok();down();down();ok();key(Up,Short);ok();down();down();ok();key(Right,Short);ok();
    assert(length==11 && sent[3]==0xf3 && !sent[6]);memcpy(pin,sent+3,8);reply(pin);
    assert(m.bt.step==BtWrite);clock_ms+=2800;tick(&a);assert(sent[3]==22 && m.bt.step==BtRestart);
    uint8_t info[82]={13,14,48,1},self[62]={5,1,14,22,55},start[5]={2},end[5]={4},chan[50]={18},empty[]={10};
    uint8_t clock_reply[5]={9};reply(info);reply(self);reply(clock_reply);reply(start);reply(end);reply(chan);reply(empty);assert(sent[3]==0xf3 && sent[1]==3);
    reply(pin);assert(m.save==Saved && m.r.ble.pin==223456 && !m.r.ble.enabled);ok();assert(m.page==Settings);
    puts("PASS: MC Bluetooth serial GET/SET, disable, full restart, same device and PIN verification");
}
static void mt_settings(void){
    {
        Model m={.active=ModeMT,.page=Settings,.section=5,.linked=true};App a={.view=&m,.uart=(void*)1};
        m.r.self=7;m.r.ready=m.r.ext_valid=true;m.r.ext_flags=7;m.last=clock_ms;
        ok();assert(m.page==MeshAlerts && m.alert_op==AlertRead && sent[3]+4==length);
        Slice req=field((Slice){sent+4,length-4},10).bytes,data=field(req,34).bytes;
        assert(field(req,21).num==7 && field(data,8).num==6 && field(data,24).num==1);
        assert(field(field(data,18).bytes,112).num==1 && field(req,53).num==13);
        uint8_t res[96]={13,7,0,0,0,21,7,0,0,0,34,12,8,6,53,13,0,0,0,18,3,122,1,'x'};
        packet(&m.r,(Slice){res,24});tick(&a);assert(m.r.ext_tone==3 && !m.alert_op);
        down();down();down();ok();down();ok();assert(m.alert_op==ToneDelay && sent[3]+4==length);
        data=field(field((Slice){sent+4,length-4},10).bytes,34).bytes;
        Slice melody=field(field(data,18).bytes,298).bytes;
        assert(melody.n==strlen(radio_tunes[0]) && !memcmp(melody.p,radio_tunes[0],melody.n));
        clock_ms+=500;tick(&a);assert(m.alert_op==ToneVerify);
        size_t n=strlen(radio_tunes[0]);res[11]=11+n;res[20]=2+n;res[22]=n;memcpy(res+23,radio_tunes[0],n);
        res[15]=8;packet(&m.r,(Slice){res,23+n});assert(m.r.tone_query==13);
        res[15]=13;packet(&m.r,(Slice){res,23+n});tick(&a);assert(m.save==Saved && m.r.ext_tone==0);
        ok();down();down();down();down();ok();assert(m.save==Applying && m.requested==6);
        clock_ms+=6600;tick(&a);m.r.ready=m.r.ext_valid=true;m.r.ext_flags=6;tick(&a);assert(m.save==Saved);
        puts("PASS: MT local RTTTL read, custom, set, stale reply, verify and LED/buzzer flags");
    }
    Model m={.active=ModeMT,.page=Settings,.section=1,.linked=true};App a={.view=&m,.uart=(void*)1};
    m.r.self=7;m.r.ready=true;unsigned before=tx;
    uint8_t owner[]={0x94,0xc3,0,22,34,20,8,7,18,16,18,2,'A','B',26,2,'A','B',34,6,1,2,3,4,5,6};
    for(unsigned i=0;i<sizeof(owner);i++)feed(&m.r,owner[i]);
    assert(m.r.owner_valid && !strcmp(m.r.long_name,"AB"));
    uint8_t unset[]={8,1};read_lora(&m.r,(Slice){unset,sizeof(unset)});
    ok();assert(m.page==MtProfile && profile_region(&m)==1 && profile_mode(&m)==0);
    Canvas ui={0};mt_draw(&ui,&m);assert(ui.buttons==2);
    ok();ui=(Canvas){0};mt_draw(&ui,&m);assert(ui.buttons==6);
    key(Right,Short);ui=(Canvas){0};mt_draw(&ui,&m);assert(ui.buttons==3);
    key(Left,Short);ok();assert(m.page==MtProfile && tx==before);
    hold();assert(m.page==MtProfile);bool seen[33][17]={0};
    for(int i=0;i<241;i++){
        unsigned region=profile_region(&m),mode=profile_mode(&m);
        assert(mt_allowed(region,mode) && !seen[region][mode]);seen[region][mode]=true;
        down();key(Up,Short);assert(profile_region(&m)==region && profile_mode(&m)==mode);down();
    }
    assert(profile_region(&m)==1 && profile_mode(&m)==0 && tx==before);
    key(Right,Short);key(Right,Short);assert(profile_region(&m)==3);
    assert(profile_mode(&m)==0);ok();ok();assert(m.page==MtProfile && tx==before);
    ok();key(Right,Short);ok();assert(m.save==Applying && tx==before+1);
    clock_ms+=6600;tick(&a);assert(!m.r.owner_valid && m.save==Verifying);
    uint8_t eu[]={8,1,56,3};read_lora(&m.r,(Slice){eu,sizeof(eu)});
    m.r.self=8;owner[7]=8;for(unsigned i=0;i<sizeof(owner);i++)feed(&m.r,owner[i]);
    m.r.ready=true;tick(&a);assert(m.save==Saved);ok();down();ok();assert(m.page==MtDevice);
    ok();assert(m.editing);strcpy(m.mt_input,"Test");mt_name_done(&a);down();ok();strcpy(m.mt_input,"TT");mt_name_done(&a);
    down();ok();assert(m.page==MtReview);key(Right,Short);ok();assert(m.save==Applying && sent[17]==0x82);
    clock_ms+=6600;tick(&a);strcpy(m.r.long_name,"Test");strcpy(m.r.short_name,"TT");m.r.ready=m.r.owner_valid=true;tick(&a);assert(m.save==Saved);
    ok();ok();key(Up,Short);ok();assert(m.page==MtReset);before=tx;hold();assert(tx==before);
    key(Right,Short);ok();assert(tx==before && m.page==MtReset);back(&a);assert(m.page==MtDevice);
    ok();key(Right,Short);hold();assert(tx==before+1 && sent[17]==0x98 && sent[18]==6 && sent[19]==1);
    hold();assert(tx==before+1);
    m.r.rebooted=true;clock_ms+=400;tick(&a);assert(m.save==Verifying);
    read_lora(&m.r,(Slice){unset,sizeof(unset)});m.r.ready=true;tick(&a);
    assert(m.save==Saved && needs_region(&m) && !writable_channel(&m));
    before=tx;assert(!send_text(&a,&m,"blocked") && tx==before);ok();assert(m.page==MtProfile);
    m.page=Chat;ok();assert(m.page==MtProfile && !m.editing && tx==before);
    m.page=Alerts;m.menu=1;unsigned count=tones;hold();assert(tones==count+1 && tx==before && !m.alerts);
    m.page=Chat;read_lora(&m.r,(Slice){eu,sizeof(eu)});assert(mt_tx_off(&m) && !writable_channel(&m));
    uint8_t active[]={8,1,56,3,72,1};read_lora(&m.r,(Slice){active,sizeof(active)});
    m.r.configured_channels=1;m.channel=2;assert(!writable_channel(&m));m.channel=0;assert(writable_channel(&m));
    m.r.ready=false;clock_ms+=26000;m.activity=clock_ms;tick(&a);assert(tx==before+1 && sent[4]==24);
    puts("PASS: region filters, changed ID, names, reset, blocked TX, recovery, buzzer test, sync retry");
}
static void radio_settings(void){
    Model m={.active=ModeMC,.page=Settings};App a={.view=&m,.uart=(void*)1};
    m.mc=(MC){.detected=true,.frequency_khz=433125,.bandwidth_hz=125000,.sf=9,.cr=5,.version=9,.repeat_known=true};
    m.r.ready=true;m.r.self=81;unsigned before=tx;
    down();ok();assert(m.page==RfEdit && m.rf.freq==433125);ok();
    assert(m.page==RfRegions && COUNT_OF(mc_presets)==27);
    for(unsigned i=0;i<COUNT_OF(mc_presets);i++) {
        assert(m.region_cursor==i);ok();assert(m.page==RfEdit && m.menu==5);
        assert(m.rf.freq==mc_presets[i].rf.freq && rf_same_modem(m.rf,mc_presets[i].rf));
        down();ok();down();
    }
    assert(back(&a) && m.page==RfEdit && tx==before);assert(back(&a));ok();down();ok();
    key(Up,Short);assert(m.digits==533125);assert(back(&a) && m.rf.freq==433125);
    ok();key(Left,Short);key(Up,Short);ok();assert(m.rf.freq==433126);
    down();key(Right,Short);down();key(Left,Short);down();key(Right,Short);
    assert(m.rf.bw==250000 && m.rf.sf==8 && m.rf.cr==6);
    down();ok();assert(m.page==RfConfirm && !m.remove_yes);ok();assert(m.page==RfEdit && tx==before);
    ok();down();ok();assert(m.page==RfResult && m.save==Verifying && tx==before+1 && sent[3]==11);
    assert(back(&a) && m.page==RfResult);m.mc.result=-1;tick(&a);assert(m.save==Unconfirmed);
    ok();assert(m.page==Settings);m.active=ModeMT;m.r.lora_valid=true;m.r.preset=true;m.r.bw_hz=250000;m.r.sf=11;m.r.cr=5;m.r.region=1;
    ok();assert(m.page==MtProfile);hold();assert(m.page==RfEdit && rf_preset(&m));down();down();key(Left,Short);assert(!rf_preset(&m));
    key(Right,Short);assert(rf_preset(&m));down();down();down();down();ok();assert(m.rf_error && m.page==RfEdit);
    key(Up,Short);key(Up,Short);key(Up,Short);key(Right,Short);down();down();down();ok();assert(m.page==RfConfirm);
    before=tx;m.r.self++;down();ok();assert(tx==before && m.page==RfResult && m.rf_error);
    ok();m.r.ready=false;ok();assert(m.page==MtResult && m.rf_error && tx==before);
    ok();m.r.ready=true;uint8_t cfg[]={8,1,56,1};read_lora(&m.r,(Slice){cfg,sizeof(cfg)});
    ok();hold();down();down();key(Left,Short);key(Up,Short);key(Up,Short);key(Up,Short);
    ok();down();ok();assert(m.page==RfResult && m.save==Applying && tx==before+1 && !m.r.ready);
    clock_ms+=6600;tick(&a);assert(m.save==Verifying && !m.r.lora_valid && sent[4]==24);
    uint8_t custom[]={24,250,1,32,10,40,5,56,1};read_lora(&m.r,(Slice){custom,sizeof(custom)});
    m.r.ready=true;tick(&a);assert(m.save==Saved && m.page==RfResult);
    puts("PASS: LoRa draft, digit edit, cancellation, confirmation, readback failure, preset and offline guards");
}
static void reopen(void){
    Model m={0};App a={.view=&m,.uart=(void*)1};
    const uint8_t config[]={0x94,0xc3,0,4,26,2,8,77,0x94,0xc3,0,2,56,1};
    uint8_t msg[]={0x94,0xc3,0,25,18,23,13,88,0,0,0,21,255,255,255,255,53,1,0,0,0,34,6,8,1,18,2,'H','i'};
    assert(connect_protocol(&a,&m,ModeMT));
    memcpy(rx,config,sizeof(config));received=sizeof(config);tick(&a);assert(m.r.ready);
    memcpy(rx,msg,sizeof(msg));received=sizeof(msg);finish_session(&a,&m);
    assert(m.r.total==1 && !m.r.history_dirty && flushed==1 && stopped==1);
    assert(length==6 && !memcmp(sent,(uint8_t[]){0x94,0xc3,0,2,32,1},6));
    // Simulate the next config burst followed by a replay and a queued direct message.
    memset(&m,0,sizeof(m));assert(connect_protocol(&a,&m,ModeMT));
    assert(length==6 && !memcmp(sent,(uint8_t[]){0x94,0xc3,0,2,24,1},6));
    memcpy(rx,config,sizeof(config));received=sizeof(config);
    memcpy(rx+received,msg,sizeof(msg));received+=sizeof(msg);
    msg[17]=2;msg[12]=77;msg[13]=msg[14]=msg[15]=0;
    memcpy(rx+received,msg,sizeof(msg));received+=sizeof(msg);tick(&a);
    assert(m.r.ready && m.r.total==2 && recent(&m.r,0)->unseen && recent(&m.r,0)->direct);
    assert(recent(&m.r,0)->id==2 && recent(&m.r,1)->id==1);
    unsigned before=tx;memset(&m,0,sizeof(m));m.active=ModeMC;finish_session(&a,&m);
    assert(tx==before && flushed==1 && stopped==2);a.uart=NULL;finish_session(&a,&m);assert(stopped==2);
    puts("PASS: MT disconnect, final RX, history reload, queued DM, duplicate suppression, MC silent exit");
}
static void session(void){
    Model m={0};App a={.view=&m,.uart=(void*)1};
    radio_preferences(&m,false);assert(m.mode==ModeAuto && m.preferred==ModeMT);
    assert(connect_protocol(&a,&m,m.preferred) && sent[0]==0x94 && sent[4]==0x18);
    clock_ms+=2300;tick(&a);assert(m.active==ModeMC && sent[0]=='<' && sent[3]==22);
    uint8_t info[82]={13,14,48,32},self[62]={5,1,14,22,55},start[5]={2,1},end[5]={4};
    mc_put(self+48,869618);mc_put(self+52,62500);self[56]=8;self[57]=5;
    uint8_t peer[148]={3,1,2,3,4,5,6};memcpy(peer+100,"Demo",5);
    reply(info);assert(sent[3]==1 && !m.r.ready);reply(self);assert(sent[3]==5 && m.history.owner==m.r.self);
    uint8_t clock_reply[5]={9};reply(clock_reply);assert(sent[3]==4 && !strcmp(m.mc.clock_status,"RTC off"));
    reply(start);reply(peer);reply(end);
    for(int i=0;i<32;i++){
        assert(sent[3]==31 && sent[4]==i);uint8_t chan[50]={18,i};
        if(!i)memcpy(chan+2,"Public",7);if(i==31) memcpy(chan+2,"Team",5);
        reply(chan);
    }
    assert(m.r.ready && m.linked && sent[3]==10 && m.r.count==1);
    assert(m.mc.frequency_khz==869618 && m.mc.bandwidth_hz==62500 && m.mc.power==14 && m.mc.sf==8 && m.mc.cr==5);
    uint8_t empty[]={10},success[]={0};reply(empty);
    Model restored={0};radio_preferences(&restored,false);assert(restored.preferred==ModeMC && restored.mode==ModeAuto);
    key(Left,Short);down();ok();assert(m.channel==31 && m.target==BROADCAST);
    ok();strcpy(m.draft,"channel test");typed(&a);assert(sent[3]==3 && sent[5]==31);
    reply(success);assert(recent(&m.r,0)->status==Accepted);
    key(Left,Short);down();ok();assert(m.target==m.r.nodes[0].id);
    ok();strcpy(m.draft,"direct test");typed(&a);assert(sent[3]==2 && !memcmp(sent+10,peer+1,6));
    uint8_t submit[10]={6,0,1,2,3,4},confirm[9]={0x82,1,2,3,4};reply(submit);reply(confirm);
    Message *msg=recent(&m.r,0);assert(msg->status==Ack && matches_chat(&m,msg,m.target,0));
    m.mc.keys[0][31]++;assert(!matches_chat(&m,msg,m.target,0));m.mc.keys[0][31]--;
    assert(setting_count(ModeMC)==9 && setting_count(ModeMT)==6);
    for(unsigned i=0;i<6;i++)assert(setting_at(ModeMC,i)==setting_at(ModeMT,i));
    assert(!strcmp(setting_at(ModeMC,2)->label,"Device") && setting_at(ModeMT,2)->mt==MtDevice);
    unsigned before=tx;key(Right,Short);key(Up,Short);ok();assert(m.page==Permissions);
    ok();down();ok();assert(m.permissions.value==5 && tx==before);back(&a);ok();
    assert(!m.permissions.value);ok();key(Up,Short);ok();assert(sent[3]==38 && sent[5]==1);
    reply(success);assert(sent[3]==1);self[46]=1;reply(self);assert(m.permissions.state==Saved);
    back(&a);assert(m.page==Settings);
    m.page=Actions;m.menu=0;m.selected=m.target;key(Up,Short);ok();assert(m.page==Permissions);
    ok();key(Up,Short);ok();assert(sent[3]==30);reply(peer);assert(sent[3]==9 && sent[37]==2);
    reply(success);assert(sent[3]==30);peer[34]=2;reply(peer);assert(m.permissions.state==Saved);
    back(&a);assert(m.page==Actions);m.page=Settings;
    before=tx;key(Up,Short);key(Up,Short);ok();assert(m.page==RfPower && m.mc.max_power==22);
    for(int i=0;i<10;i++)key(Right,Short);assert(m.power_draft==22);ok();ok();
    assert(m.page==RfPower && tx==before);ok();down();ok();assert(sent[3]==12 && sent[4]==22);
    reply(success);assert(sent[3]==1);reply(self);assert(m.save==Unconfirmed);ok();
    m.mc.max_power=14;ok();key(Right,Short);assert(m.power_draft==14);m.mc.max_power=22;
    key(Right,Short);ok();down();ok();reply(success);self[2]=15;reply(self);assert(m.save==Saved && m.mc.power==15);ok();
    puts("PASS: TX power limit, cancel, command 12, mismatch and verified readback");
    MC copy=m.mc;uint8_t rename_frame[40];
    assert(!mc_set_name(&copy,&m.r,rename_frame,1,"12345678901234567890123456789012"));
    assert(!mc_set_name(&copy,&m.r,rename_frame,1,"bad\xC2"));
    assert(mc_set_name(&copy,&m.r,rename_frame,1,"1234567890123456789012345678901")==35);
    key(Up,Short);ok();assert(m.page==MeshAlerts && sent[1]==3 && sent[3]==0xf2);
    uint8_t alerts[]={0xf2,0x41,1,6,0};reply(alerts);assert(m.r.ext_valid && m.r.ext_flags==6);
    ok();down();down();down();ok();down();ok();assert(sent[1]==5 && sent[6]==7 && sent[7]==1);
    assert(back(&a) && m.page==MeshAlerts);alerts[3]=7;alerts[4]=1;reply(alerts);
    assert(m.save==Saved && !m.dirty);ok();assert(back(&a));ok();reply(alerts);assert(m.r.ext_flags==7);
    ok();down();down();down();down();ok();reply(alerts);assert(m.save==Unconfirmed);assert(back(&a));
    puts("PASS: MeshCore alert query, tone, save, cancel and mismatch");
    before=tx;key(Up,Short);key(Up,Short);key(Up,Short);ok();assert(m.page==McDevice);
    key(Up,Short);ok();assert(m.page==RfClock && m.mc.clock_read_only);tick(&a);
    assert(sent[3]==5);reply(clock_reply);assert(m.mc.clock_sample && tx==before+1);
    assert(!m.zone_draft);key(Left,Short);assert(m.zone_draft==81 && !m.mc.zone);
    ok();tick(&a);assert(sent[3]==5 && !m.mc.clock_read_only && m.mc.zone==81);reply(clock_reply);
    assert(back(&a) && m.page==McDevice && m.menu==3);down();before=tx;ok();assert(m.editing);
    strcpy(m.mt_input,"   ");mc_name_done(&a);assert(m.page==McDevice && m.rf_error && tx==before);
    ok();strcpy(m.mt_input,"  Test  ");mc_name_done(&a);assert(m.page==McDevice && tx==before);
    down();ok();assert(m.page==RfConfirm && !m.remove_yes);
    ok();assert(m.page==McDevice && tx==before && !strcmp(m.name_draft,"Test"));ok();
    down();ok();assert(sent[3]==8 && sent[1]==5 && !memcmp(sent+4,"Test",4));reply(success);
    assert(sent[3]==1);reply(self);assert(m.save==Unconfirmed);ok();ok();ok();
    strcpy(m.mt_input,"Test");mc_name_done(&a);down();ok();down();ok();reply(success);memcpy(self+58,"Test",4);reply(self);
    assert(m.save==Saved && !strcmp(m.mc.node_name,"Test"));ok();ok();ok();assert(!strcmp(m.mt_input,"Test"));
    mc_name_done(&a);down();ok();assert(m.rf_error && m.page==McDevice);assert(back(&a));
    puts("PASS: MC node name, blank, cancel, wire format, mismatch, readback and unchanged name");
    before=tx;down();down();down();down();down();key(Right,Short);assert(m.page==Settings && tx==before);
    ok();assert(sent[3]==7 && sent[4]==0 && tx==before+1 && current_view==2);
    ok();assert(tx==before+1 && m.advert_pending);reply(success);
    assert(!strcmp(popup_status,"Accepted") && !m.advert_pending);
    clock_ms+=999;tick(&a);assert(current_view==2);clock_ms++;tick(&a);
    assert(current_view==0 && m.page==Settings && m.section==7 && tx==before+1);
    a.uart=NULL;ok();assert(current_view==2 && !strcmp(popup_status,"Not sent") && tx==before+1);
    a.uart=(void*)1;clock_ms+=1000;tick(&a);assert(current_view==0);
    down();down();ok();assert(m.page==RadioMode);down();ok();assert(m.mode==ModeMT && !m.r.total && sent[0]==0x94);
    clock_ms+=2500;tick(&a);assert(m.active==ModeMT && sent[0]==0x94);
    uint8_t mt[]={0x94,0xc3,0,4,26,2,8,43,0x94,0xc3,0,2,56,1};
    memcpy(rx,mt,sizeof(mt));received=sizeof(mt);tick(&a);assert(m.r.self==43 && m.r.ready && !m.r.total);
    clock_ms+=31000;tick(&a);assert(sent[4]==0x3a && !sent[5]);
    clock_ms+=5100;tick(&a);clock_ms+=5100;tick(&a);assert(!m.r.ready && m.active==ModeMT && sent[4]==0x18);
    key(Right,Short);ok();down();ok();assert(m.mode==ModeMC && sent[3]==22);
    reply(info);reply(self);reply(clock_reply);assert(m.r.total==2 && recent(&m.r,0)->status==Ack && recent(&m.r,1)->channel==31);
    assert(!memcmp(recent(&m.r,0)->peer_key,peer+1,32));
    reply(start);reply(peer);reply(end);
    for(int i=0;i<32;i++){uint8_t ch[50]={18,i};if(i==31)memcpy(ch+2,"Team",5);reply(ch);}reply(empty);
    m.selected=m.r.nodes[0].id;m.owner=m.r.self;change_node(&a,&m,RemoveNode);
    uint8_t rejected[]={1,2};reply(rejected);assert(m.r.total==2 && m.r.count==1);
    change_node(&a,&m,RemoveNode);assert(m.r.total==2);reply(success);
    assert(m.r.total==1 && !m.r.count && recent(&m.r,0)->channel==31 && m.page==Chats);
    m.page=Chat;puts("PASS: rejected delete keeps DMs, confirmed delete clears only matching DMs");
    radio_preferences(&restored,false);assert(restored.mode==ModeMC);
    uint8_t pause[]={0xf1},resume[]={0xf0};before=tx;reply(pause);
    clock_ms+=5000;tick(&a);assert(m.mc.paused && !m.r.ready && tx==before && !send_text(&a,&m,"ignore"));
    reply(resume);assert(!m.mc.paused && tx==before+1 && sent[3]==22 && !m.r.ready);
    puts("PASS: BLE ownership, no transmit while paused, fresh handshake on disconnect");
    self[4]++;info[3]=1;start[1]=0;reply(info);reply(self);reply(clock_reply);reply(start);reply(end);
    uint8_t blank[50]={18},list[32];reply(blank);reply(empty);assert(!channels(&m.r,list));
    key(Left,Short);down();ok();assert(!m.editing && !writable_channel(&m));
    m.r.configured_channels=m.mc.channels=1u<<31;m.linked=false;tick(&a);
    assert(channels(&m.r,list)==1 && list[0]==31 && m.channel==31 && writable_channel(&m) && !back(&a));
    assert(option_byte(&(uint8_t){3},true,"radio.bin"));radio_preferences(&restored,false);assert(restored.mode==ModeAuto);
    puts("PASS: empty list, missing channel zero, home channel 31, radio settings fallback");
    printf("PASS: Auto detect, 32 channels, keyboard, DM ACK, one-click advert, 1s popup, manual modes, heartbeat, SD isolation. Host model %zu bytes\n",sizeof(Model));
}
static void tone_tests(void){
    Model m={.active=ModeMC,.page=Alerts,.menu=3,.channel_tone=1,.dm_tone=3};
    App a={.view=&m};unsigned before=tx;
    assert(option_byte(&(uint8_t){7},true,"alerts.bin"));
    assert(preferences(&m,false) && m.alerts==7 && m.channel_tone==1 && m.dm_tone==3);
    key(Right,Short);assert(last_tone==2 && m.channel_tone==2);down();ok();assert(m.dm_tone==4 && last_tone==4);
    unsigned heard=tones;hold();assert(tones==heard+1 && last_tone==4);
    m.page=Actions;m.selected=BROADCAST;m.selected_channel=3;m.menu=1;
    ok();assert(!channel_sound(&m,3) && channel_sound(&m,2)==2);
    m.active=ModeMT;assert(channel_sound(&m,3)==2);m.active=ModeMC;
    Model restored={.active=ModeMC};assert(preferences(&restored,false) && restored.dm_tone==4 && !channel_sound(&restored,3));
    unsigned prev=m.r.newest;heard=tones;
    record_msg(&m.r,BROADCAST,1,false,Incoming,(Slice){0});recent(&m.r,0)->channel=3;
    incoming_sound(&a,&m,prev);assert(tones==heard);
    record_msg(&m.r,100,2,true,Incoming,(Slice){0});
    record_msg(&m.r,BROADCAST,3,false,Incoming,(Slice){0});
    incoming_sound(&a,&m,prev);assert(tones==heard+1 && last_tone==4);
    m.dm_tone=0;incoming_sound(&a,&m,prev);assert(tones==heard+2 && last_tone==2);
    m.alerts=0;incoming_sound(&a,&m,prev);assert(tones==heard+2 && tx==before);
    fail=true;assert(!preferences(&m,true));fail=false;
    assert(preferences(&m,false) && m.dm_tone==4 && m.alerts==7);
    m.page=Chats;m.r.self=123;m.r.count=2;m.r.nodes[0].id=100;m.r.nodes[1].id=101;
    uint8_t list[MC_CHANNEL_CAP];m.node=channels(&m.r,list);hold();
    assert(m.page==Actions && m.selected==100);down();ok();assert(!peer_sound(&m,100) && peer_sound(&m,101)==4);
    heard=tones;incoming_sound(&a,&m,prev);assert(tones==heard+1 && last_tone==2);
    ok();hold();assert(last_tone==1 && peer_sound(&m,100)==1);
    restored.active=ModeMC;assert(preferences(&restored,false) && peer_sound(&restored,100)==1);
    restored.active=ModeMT;assert(peer_sound(&restored,100)==4);
    down();down();ok();assert(m.page==Details);down();assert(m.detail==1);
    ok();assert(m.detail==2 && m.query_busy);assert(back(&a) && !m.detail);assert(back(&a));
    down();down();ok();assert(m.page==DeletePrompt && !m.remove_yes);ok();
    assert(m.page==Actions && tx==before);
    puts("PASS: legacy alert settings, preview, protocol isolation, channel mute, DM priority, SD failure");
}
static void list_layout(void){
    Contact p={.id=0xABCDEF,.name="Long contact name test",.favorite=true};
    for(unsigned i=0;i<5;i++){
        Canvas c={0};expected_right=i?"NODE":"CDEF";
        if(i)strcpy(p.short_name,"NODE");
        contact_row(&c,i%4,&p,true,true);assert(c.lines==1 && c.selected==1);
        scroll_track_at(&c,5,4,i,4);assert(c.thumb==14+(10*i+2)/4);
    }
    expected_right=NULL;
    puts("PASS: contact columns, short names, ID fallback, unread, favorite and Chats scrollbar");
    Model m={0};
    for(unsigned n=0;n<=QUICK_CAP;n++){
        m.phrases.count=n;
        if(n)strcpy(m.phrases.items[n-1],"A very long quick message to check clipping");
        unsigned total=n+(n<QUICK_CAP);
        for(unsigned i=0;i<total;i++){
            m.phrase=i;m.phrase_offset=i<n?10:0;Canvas c={0};quick_rows(&c,&m);
            assert(c.selected==1 && c.lines==MIN(total,5) && !c.buttons);
            assert((c.dots!=0)==(total>5));
            if(total>5 && !i)assert(c.thumb==14);
            if(total>5 && i==total-1)assert(c.thumb+c.height==63);
        }
    }
    for(unsigned rows=3;rows<=5;rows++)for(unsigned n=rows+1;n<=96;n++){
        int prev=0;
        for(unsigned i=0;i<n;i++){
            unsigned first=list_start(i,n,rows);assert(first<=i && i<first+rows && first+rows<=n);
            Canvas c={0};scroll_track(&c,n,rows,first);assert(c.thumb>=prev);prev=c.thumb;
            if(i==n-1)assert(c.thumb+c.height==(rows==3?45:63));
        }
    }
    puts("PASS: five quick rows, all capacities, long text, selection and scrollbar bounds");
}
int main(){
    tone_tests();
    list_layout();
    Model m={.r={.self=123,.ready=true},.target=345,.channel=2};
    App a={.view=&m,.uart=(void*)1};
    assert(phrases_io(&m.phrases,false) && m.phrases.count==5);
    hold();key(Ok,Repeat);assert(m.page==QuickList && tx==0);
    key(Up,Short);ok();assert(m.editing && m.phrase==5);
    strcpy(m.phrase_text,"Test phrase 123");phrase_saved(&a);
    assert(!tx && m.phrases.count==6);key(Right,Short);assert(m.phrase_offset==10);
    hold();ok();assert(m.editing);strcpy(m.phrase_text,"Hello");phrase_saved(&a);
    assert(phrases_io(&m.phrases,false) && !strcmp(m.phrases.items[5],"Hello"));
    hold();down();ok();assert(m.page==QuickDelete);ok();assert(m.phrases.count==6 && !tx);
    m.reading=true;m.scroll=2;m.r.ready=false;ok();assert(!tx);m.r.ready=true;ok();assert(tx==1 && m.page==Chat);
    assert(m.reading && !m.scroll);m.reading=false;
    Message *last=recent(&m.r,0);assert(last->direct && last->peer==345 && last->channel==2 && !strcmp(last->text,"Hello"));
    m.target=BROADCAST;hold();key(Up,Short);key(Up,Short);hold();down();ok();down();ok();
    assert(phrases_io(&m.phrases,false) && m.phrases.count==5 && tx==1);
    key(Down,Short);ok();assert(tx==2 && !recent(&m.r,0)->direct && recent(&m.r,0)->channel==2);
    fail=true;assert(!phrases_change(&m.phrases,0,NULL) && m.phrases.count==5);fail=false;
    while(m.phrases.count) assert(phrases_change(&m.phrases,0,NULL));
    assert(phrases_io(&m.phrases,false) && !m.phrases.count);
    assert(!phrases_change(&m.phrases,0,"   "));
    for(int i=0;i<QUICK_CAP;i++) assert(phrases_change(&m.phrases,i,"text"));
    assert(!phrases_change(&m.phrases,QUICK_CAP,"extra"));
    puts("PASS: quick add/edit/delete, cancel, offline guard, DM, channel, SD errors, capacity");
    m.r=(Radio){.self=123};m.page=Chats;m.node=1;m.history.owner=123;
    for(int i=0;i<40;i++) {
        record_msg(&m.r,345,i,i%3==0,Incoming,(Slice){(uint8_t*)"msg",3});
        recent(&m.r,0)->channel=i%3==1?2:0;
    }
    hold();down();down();ok();assert(m.page==ClearPrompt && selected_count(&m)==8);
    ok();assert(m.page==Actions && m.r.total==24);ok();down();fail=true;ok();fail=false;
    assert(m.r.total==24 && selected_count(&m)==8);
    ok();hold();down();down();ok();down();ok();assert(m.page==ClearResult && m.r.total==16 && m.history.generation==2);
    for(int slot=0;slot<2;slot++){
        char path[64];snprintf(path,sizeof(path),"chat-0000007B-%d.bin",slot);FILE*f=fopen(path,"rb");assert(f);
        uint8_t buf[HistoryMax];size_t len=fread(buf,1,sizeof(buf),f);fclose(f);
        assert(history_unpack(&m.r,buf,len) && m.r.total==16 && !selected_count(&m));
        uint8_t list[8];assert(channels(&m.r,list)==2 && list[1]==2);
        for(int i=0;i<16;i++)assert(recent(&m.r,i)->id==39-i/2*3-i%2);
    }
    ok();m.r.nodes[0].id=345;m.r.count=1;m.node=2;hold();down();down();ok();down();ok();
    assert(m.r.total==8 && m.r.count==1 && tx==2);history_io(&m.history,&m.r,false);
    assert(m.r.total==8 && !selected_count(&m));
    ok();hold();down();down();ok();assert(m.page==ClearResult && !strcmp(m.clear_result,"No messages to clear") && m.r.total==8);
    puts("PASS: clear, cancel, SD rollback, ring order, both snapshots, channel retention, DM isolation");
    m.target=BROADCAST;m.channel=0;
    m.r.total=0;m.r.ready=false;Canvas empty={0};timeline(&empty,&m);assert(empty.buttons==5);
    m.r.ready=true;empty=(Canvas){0};timeline(&empty,&m);assert(empty.buttons==7 && !empty.dots);
    m.page=Chat;down();assert(!m.reading);
    for(int i=0;i<7;i++)record_msg(&m.r,BROADCAST,30+i,false,Incoming,(Slice){(uint8_t*)"Hi",2});
    Canvas normal={0};timeline(&normal,&m);assert(normal.buttons==7 && normal.lines==3);
    down();Canvas wide={0};timeline(&wide,&m);assert(m.reading && !wide.buttons && wide.lines==5 && !m.scroll);
    assert(normal.dots==16 && normal.thumb+normal.height==45 && wide.dots==25 && wide.thumb+wide.height==63);
    key(Up,Short);assert(m.scroll==1);Canvas mid={0};timeline(&mid,&m);assert(mid.thumb>14 && mid.thumb<wide.thumb);
    key(Up,Short);key(Up,Short);Canvas oldest={0};timeline(&oldest,&m);assert(m.scroll==2 && oldest.thumb==14 && oldest.height==wide.height);
    down();down();assert(!m.scroll && m.reading);
    key(Up,Short);assert(back(&a) && m.reading && !m.scroll);
    key(Up,Short);ok();assert(m.editing);strcpy(m.draft,"Test");typed(&a);
    Canvas after={0};timeline(&after,&m);assert(!m.unsent && !m.scroll && m.reading && !after.buttons && after.lines==5);
    m.r.retained_channels=0;m.r.configured_channels=9;key(Left,Short);assert(m.page==Chats && !m.node);down();ok();assert(m.channel==3 && !m.reading);
    down();assert(!m.reading);key(Left,Short);assert(m.node==1);key(Up,Short);ok();assert(!m.channel);
    puts("PASS: three-row footer, five-row reading, Back, sparse channels and empty chat");
    m.reading=true;
    for(int st=Submitted;st<=Unknown;st++)for(int n=1;n<=100;n++){
        char text[101];memset(text,n%2?'X':'i',n);if(n>12 && n%3==0)text[n-6]=' ';
        m.r.total=0;m.scroll=0;record_msg(&m.r,BROADCAST,77,false,st,(Slice){(uint8_t*)text,n});
        Canvas c={0};timeline(&c,&m);assert(c.lines && c.icons && !c.buttons && c.end<=122);
        if(c.lines<5)assert(!c.dots && !c.height);
        m.reading=false;Canvas small={0};timeline(&small,&m);assert(small.lines<=3 && small.icons && small.buttons==7);m.reading=true;
        if(c.lines==5){c=(Canvas){0};m.scroll=1;timeline(&c,&m);assert(!m.scroll || !c.icons);}
    }
    puts("PASS: 700 messages in both views, status x=114..122, scrollbar x=125..127, top/middle/bottom");
    session();
    reopen();
    radio_settings();
    mt_settings();
    pairing_test();
    received = 0;
    App uart_test = {.drops = 3};
    Model idle = {0};
    unsigned newest = 0;
    receive_pending(&uart_test, &idle, &newest);
    assert(idle.r.errors == 3 && uart_test.drops == 0);
    receive_pending(&uart_test, &idle, &newest);
    assert(idle.r.errors == 3);
    puts("PASS: UART drops are counted exactly once on idle ticks");
    Power gauge = {true, 63};
    int port = 1;
    App battery = {.power=&gauge,.uart=&port,.view=&idle};
    unsigned start = tx;
    idle.active=ModeMC;idle.mc.paused=true;idle.mc.since=clock_ms;
    tick(&battery);
    uint8_t mc_power[]={'<',4,0,0xf4,0x41,1,63};
    assert(tx==start+1 && length==7 && !memcmp(sent,mc_power,7) && idle.mc.paused);
    meshtalk_report_battery(&battery,ModeMC,clock_ms+29999);
    assert(tx==start+1);
    gauge.charge=0;
    meshtalk_report_battery(&battery,ModeMT,UINT32_MAX-500);
    uint8_t mt_power[]={0x94,0xc3,0,6,0xfa,0x7f,3,0x42,1,0};
    assert(tx==start+2 && length==10 && !memcmp(sent,mt_power,10));
    gauge.charge=100;
    meshtalk_report_battery(&battery,ModeMT,29498);
    assert(tx==start+2);
    meshtalk_report_battery(&battery,ModeMT,29499);
    assert(tx==start+3 && sent[9]==100);
    gauge.charge=101;meshtalk_report_battery(&battery,ModeMT,59499);
    gauge=(Power){false,0};meshtalk_report_battery(&battery,ModeMT,89499);
    assert(tx==start+3);
    puts("PASS: battery UART frames, BLE pause, real zero, invalid gauge, refresh and rollover");
}
"""
source = (
    stubs
    + part("typedef enum {", "static void row_text(")
    + part("static bool belongs", "static void header")
    + part("// Host UI tests start here", "static void draw(")
    + part("static void sync_radio", "int32_t gat_mesh_main")
    + tests
)
source = source.replace(
    '#include "device_ui.h"', '#undef MESHTALK_NO_RF_DRAW\n#include "device_ui.h"'
)
with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    (d / "storage").mkdir()
    (d / "storage/storage.h").touch()
    flags = ["-fsanitize=address,undefined"] if os.getenv("SANITIZE") else []
    subprocess.run(
        ["cc", *flags, "-I", tmp, "-I", str(root), "-x", "c", "-", "-o", "test"],
        input=source.encode(),
        cwd=d,
        check=True,
    )
    subprocess.run(["./test"], cwd=d, check=True)
