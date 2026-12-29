"""Exercise the actual snapshot implementation with a temporary filesystem."""

from pathlib import Path
import subprocess
import tempfile

src = r"""
#include <stdio.h>
#include <assert.h>
#include <stdbool.h>
#include <errno.h>
#define HISTORY_HOST_TEST
#define APP_DATA_PATH(s) s
#define furi_record_open(x) NULL
#define furi_record_close(x) ((void)0)
#define storage_common_mkdir(s,p) ((void)0)
#define storage_file_get_error(f) errno
#define FSE_NOT_EXIST ENOENT
#define FSAM_WRITE 1
#define FSAM_READ 0
#define FSOM_CREATE_ALWAYS 1
#define FSOM_OPEN_EXISTING 0
typedef int Storage;
typedef FILE *File;
static File stream;
static File *storage_file_alloc(Storage *s){return &stream;}
static void storage_file_free(File *f){assert(!*f);}
static bool storage_file_open(File *f,const char *path,int write,int mode){
    *f=fopen(path,write?"wb":"rb");return *f!=NULL;
}
static bool storage_file_close(File *f){int err=*f?fclose(*f):0;*f=NULL;return !err;}
static long storage_file_size(File *f){fseek(*f,0,SEEK_END);long n=ftell(*f);rewind(*f);return n;}
static bool partial;
#define storage_file_write(f,p,n) fwrite(p,1,partial?(n)/2:(n),*f)
#define storage_file_sync(f) (fflush(*f)==0)
#define storage_file_read(f,p,n) fread(p,1,n,*f)
#include "history.h"
int main(void){
    History h={0};Radio r={.self=200};
    history_io(&h,&r,false);assert(!h.error && r.history_dirty);
    history_io(&h,&r,true);assert(h.generation==1 && !r.history_dirty);
    unsigned char text[237];memset(text,'x',sizeof(text));
    for(int i=1;i<=30;i++) {
        record_msg(&r,333,i,i%2,i%2?Incoming:Ack,(Slice){text,sizeof(text)});
        recent(&r,0)->channel=3;recent(&r,0)->unseen=i%2;
    }
    history_io(&h,&r,true);assert(h.generation==2);
    history_io(&h,&r,false);assert(h.generation==2 && r.total==24 && !r.history_dirty);
    for(int i=0;i<24;i++) {
        Message *m=recent(&r,i);
        assert(m->id==30-i && m->peer==333 && m->channel==3 && m->direct==i%2);
        assert(m->unseen==i%2 && strlen(m->text)==237 && m->status==(i%2?Incoming:Ack));
    }
    record_msg(&r,333,31,true,Submitted,(Slice){text,4});
    partial=true;history_io(&h,&r,true);assert(h.error && r.history_dirty && h.generation==2);
    partial=false;history_io(&h,&r,false);assert(h.generation==2 && recent(&r,0)->id==30);
    record_msg(&r,333,32,true,Accepted,(Slice){text,3});
    history_io(&h,&r,true);history_io(&h,&r,false);
    assert(h.generation==3 && recent(&r,0)->status==NoAck);
    r.self=201;history_io(&h,&r,false);assert(r.total==0 && h.generation==0);
    r.self=200;history_io(&h,&r,false);assert(r.total==24 && recent(&r,0)->id==32);
    for(int slot=1;slot>=0;slot--){
        FILE *f=fopen(slot?"chat-000000C8-1.bin":"chat-000000C8-0.bin","r+b");
        assert(f);fseek(f,45,SEEK_SET);fputc('z',f);fclose(f);
        history_io(&h,&r,false);
        if(slot) assert(h.generation==2 && recent(&r,0)->id==30);
        else assert(h.blocked && h.error && !r.total);
    }
    uint8_t key[32]={1};r.mc_identity=key;history_io(&h,&r,false);assert(!h.blocked&&!r.total);
    for(int i=0;i<24;i++) {
        record_msg(&r,333,i,i%2,Accepted,(Slice){text,sizeof(text)});
        recent(&r,0)->channel=i+8;
    }
    history_io(&h,&r,true);assert(!h.error);key[31]=1;history_io(&h,&r,false);assert(!r.total);
    key[31]=0;history_io(&h,&r,false);assert(r.total==24);
    for(int i=0;i<24;i++) {
        Message *m=recent(&r,23-i);assert(m->channel==i+8 && m->status==(i%2?NoAck:Accepted));
    }
    r.mc_identity=NULL;history_io(&h,&r,false);assert(h.blocked && h.error);
    puts("PASS: history reload, overflow, status, protocol and full-key isolation, interrupted write, fallback, corruption");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "test"
    subprocess.run(
        [
            "cc",
            "-I",
            str(Path(__file__).resolve().parent),
            "-x",
            "c",
            "-",
            "-o",
            str(exe),
        ],
        input=src.encode(),
        check=True,
    )
    subprocess.run([str(exe)], cwd=tmp, check=True)
