#!/usr/bin/env python3
"""Exercise the actual USB input module against a fake CDC HAL (not physical hardware)."""
import ctypes as C
import pathlib
import subprocess
import tempfile
import unittest

from test_secure_import import BRIDGE, ROOT, host

HEADERS = {
    "furi.h": r"""
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#define UNUSED(x) (void)(x)
typedef struct FuriThread FuriThread;
typedef struct FuriMutex FuriMutex;
typedef struct FuriMessageQueue FuriMessageQueue;
uint32_t furi_get_tick(void);
uint32_t furi_ms_to_ticks(uint32_t value);
""",
    "furi_hal_usb.h": r"""
#pragma once
#include "furi.h"
typedef struct { int dummy; } FuriHalUsbInterface;
FuriHalUsbInterface* furi_hal_usb_get_config(void);
bool furi_hal_usb_set_config(FuriHalUsbInterface*, void*);
""",
    "furi_hal.h": '#pragma once\n#include "furi_hal_usb.h"\n',
    "gui/gui.h": '#pragma once\n#include "furi.h"\ntypedef struct Gui Gui;\n',
    "gui/view_port.h": "#pragma once\ntypedef struct ViewPort ViewPort;\n",
    "input/input.h": "#pragma once\n",
    "furi_hal_usb_cdc.h": r"""
#pragma once
#include "furi_hal_usb.h"
#define CDC_DATA_SZ 64
typedef enum { CdcStateDisconnected, CdcStateConnected } CdcState;
typedef struct {
    void (*rx_ep_callback)(void*);
    void (*state_callback)(void*, CdcState);
} CdcCallbacks;
extern FuriHalUsbInterface usb_cdc_dual;
void furi_hal_cdc_set_callbacks(uint8_t, CdcCallbacks*, void*);
int32_t furi_hal_cdc_receive(uint8_t, uint8_t*, size_t);
void furi_hal_cdc_send(uint8_t, uint8_t*, size_t);
""",
}

USB_BRIDGE = r"""
#include "app/fp_usb_input.h"
#include <furi_hal_usb_cdc.h>
struct FpBackend { bool unlocked; };
static struct FpBackend backend;
FuriHalUsbInterface usb_cdc_dual, previous;
static FuriHalUsbInterface* config = &previous;
static CdcCallbacks* callbacks;
static void* context;
static uint32_t tick;
static uint8_t rx[FP_IMPORT_FRAME_MAX+4], tx[FP_IMPORT_HELLO_SIZE];
static size_t rx_len, rx_offset, tx_len;
bool fp_backend_is_unlocked(const FpBackend* b) { return b && b->unlocked; }
void fp_backend_close_record(FpRecordView* r) { fp_secure_zero(r,sizeof(*r)); }
uint32_t furi_get_tick(void) { return tick; }
uint32_t furi_ms_to_ticks(uint32_t t) { return t; }
FuriHalUsbInterface* furi_hal_usb_get_config(void) { return config; }
bool furi_hal_usb_set_config(FuriHalUsbInterface* c,void* p) { (void)p; config=c; return true; }
void furi_hal_cdc_set_callbacks(uint8_t i,CdcCallbacks* cb,void* p) {
    (void)i; callbacks=cb; context=p;
}
int32_t furi_hal_cdc_receive(uint8_t i,uint8_t* out,size_t cap) {
    (void)i; size_t n=rx_len-rx_offset; if(n>cap)n=cap;
    memcpy(out,rx+rx_offset,n); rx_offset+=n; return (int32_t)n;
}
void furi_hal_cdc_send(uint8_t i,uint8_t* in,size_t n) {
    (void)i; if(n<=sizeof(tx)) { memcpy(tx,in,n); tx_len=n; }
}
FpApp* usb_new(int unlocked,int master_screen,int edit,int password_only) {
    FpApp* a=calloc(1,sizeof(*a));
    backend.unlocked=unlocked; a->backend=&backend;
    a->scene=master_screen?FpSceneUnlock:password_only?FpSceneAdd:FpSceneMenu;
    a->add_field=2; a->draft.id=edit?42:0;
    tick=0; config=&previous; callbacks=NULL; rx_len=rx_offset=tx_len=0;
    return a;
}
void usb_free(FpApp* a) {
    if(a->scene==FpSceneUsbEntry)fp_usb_input_stop(a);
    fp_secure_zero(a,sizeof(*a));free(a);
}
int usb_start(FpApp* a){return fp_usb_input_start(a);}
int usb_accept(FpApp* a){return fp_usb_input_accept(a);}
void usb_stop(FpApp* a){fp_usb_input_stop(a);}
int usb_ready(FpApp* a){return a->usb_ready;}
int usb_active(FpApp* a){return a->scene==FpSceneUsbEntry;}
int usb_restored(void){return config==&previous && !callbacks;}
int usb_disabled(void){return config==NULL && !callbacks;}
void usb_arm(FpApp* a){fp_usb_input_arm(a);}
void usb_draw_hidden(FpApp* a){fp_usb_input_hidden_drawn(a);}
int usb_status(FpApp* a){return a->status;}
const char* usb_code(FpApp* a){return a->usb_import.code;}
const char* usb_draft_password(FpApp* a){return a->draft.password;}
const char* usb_draft_service(FpApp* a){return a->draft.service;}
int usb_draft_safe(FpApp* a){return !a->draft.id && a->draft.high_value;}
int usb_wiped(FpApp* a) {
    uint8_t zero[sizeof(a->usb_import)]={0};
    return !memcmp(zero,&a->usb_import,sizeof(zero));
}
void usb_advance(FpApp* a,uint32_t ms){tick+=ms;fp_usb_input_poll(a);}
void usb_disconnect(FpApp* a) {
    if(callbacks) callbacks->state_callback(context,CdcStateDisconnected);
    fp_usb_input_poll(a);
}
void usb_feed(FpApp* a,const uint8_t* p,size_t n){
    if(n>sizeof(rx)||!callbacks)return;
    memcpy(rx,p,n);rx_len=n;rx_offset=0;
    callbacks->rx_ep_callback(context);
    fp_usb_input_poll(a);
}
int usb_hello(uint8_t* out){memcpy(out,tx,tx_len);return tx_len;}
"""


class UsbSessionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        temp = pathlib.Path(cls.temp.name)
        for name, content in HEADERS.items():
            path = temp / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content)
        bridge = temp / "bridge.c"
        bridge.write_text(BRIDGE + USB_BRIDGE)
        lib = temp / "usb.so"
        subprocess.run(
            [
                "cc",
                "-std=c11",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-fPIC",
                "-shared",
                "-I",
                str(temp),
                "-I",
                str(ROOT),
                str(bridge),
                str(ROOT / "app/fp_usb_input.c"),
                str(ROOT / "app/fp_import_protocol.c"),
                str(ROOT / "core/fp_memory.c"),
                "-lcrypto",
                "-o",
                str(lib),
            ],
            check=True,
        )
        cls.c = C.CDLL(str(lib))
        cls.c.usb_new.argtypes = [C.c_int] * 4
        cls.c.usb_new.restype = C.c_void_p
        for name in (
            "usb_free",
            "usb_start",
            "usb_accept",
            "usb_stop",
            "usb_ready",
            "usb_active",
            "usb_status",
            "usb_code",
            "usb_draft_password",
            "usb_draft_service",
            "usb_draft_safe",
            "usb_wiped",
            "usb_disconnect",
            "usb_arm",
            "usb_draw_hidden",
        ):
            getattr(cls.c, name).argtypes = [C.c_void_p]
        for name in ("usb_code", "usb_draft_password", "usb_draft_service"):
            getattr(cls.c, name).restype = C.c_char_p
        cls.c.usb_feed.argtypes = [C.c_void_p, C.c_char_p, C.c_size_t]
        cls.c.usb_advance.argtypes = [C.c_void_p, C.c_uint32]
        cls.c.usb_hello.argtypes = [C.c_void_p]
        cls.c.usb_hello.restype = C.c_int

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def create(self, unlocked=1, master=0, edit=0, password_only=0):
        app = self.c.usb_new(unlocked, master, edit, password_only)
        self.addCleanup(self.c.usb_free, app)
        return app

    def feed(self, app, payload):
        self.c.usb_feed(app, payload, len(payload))

    def packet(self, app, mode, payload):
        self.assertTrue(self.c.usb_start(app))
        secret = bytes.fromhex(self.c.usb_code(app).decode())
        self.assertTrue(self.c.usb_disabled())
        self.c.usb_arm(app)
        self.assertEqual(self.c.usb_code(app), b"")
        self.c.usb_advance(app, 300)
        self.assertTrue(self.c.usb_disabled())  # no redraw yet
        self.c.usb_draw_hidden(app)
        self.c.usb_advance(app, 249)
        self.assertTrue(self.c.usb_disabled())
        self.c.usb_advance(app, 1)
        self.assertFalse(self.c.usb_disabled())
        self.feed(app, b"?")
        self.feed(app, b"\n")
        hello = C.create_string_buffer(host.HELLO_SIZE)
        self.assertEqual(self.c.usb_hello(hello), host.HELLO_SIZE)
        sid = host.parse_hello(hello.raw, mode)
        return host.make_frame(secret, sid, mode, payload)

    def test_fragmented_record_requires_physical_accept(self):
        app = self.create()
        payload = host.record_payload("s" * 32, "l" * 48, "p" * 64, "d" * 48)
        frame = self.packet(app, host.MODE_RECORD, payload)
        self.assertFalse(self.c.usb_accept(app))
        for i in range(0, len(frame), 17):
            self.feed(app, frame[i : i + 17])
        self.assertTrue(self.c.usb_ready(app))
        self.assertEqual(self.c.usb_draft_password(app), b"")
        self.assertTrue(self.c.usb_accept(app))
        self.assertEqual(self.c.usb_draft_password(app), b"p" * 64)
        self.assertEqual(self.c.usb_draft_service(app), b"s" * 32)
        self.assertTrue(self.c.usb_draft_safe(app))
        self.assertTrue(self.c.usb_restored())
        self.assertTrue(self.c.usb_wiped(app))

    def test_password_only(self):
        app = self.create(password_only=1)
        self.feed(app, self.packet(app, host.MODE_PASSWORD, b"example"))
        self.assertTrue(self.c.usb_accept(app))
        self.assertEqual(self.c.usb_draft_password(app), b"example")

    def test_reject_legacy_plaintext(self):
        app = self.create()
        self.assertTrue(self.c.usb_start(app))
        self.c.usb_arm(app)
        self.c.usb_draw_hidden(app)
        self.c.usb_advance(app, 250)
        self.feed(app, b"?\n")
        self.feed(app, b"plaintext\n" + b"x" * 50)
        self.assertFalse(self.c.usb_active(app))
        self.assertTrue(self.c.usb_wiped(app))

    def test_disconnect_and_cancel(self):
        for disconnect in (True, False):
            app = self.create()
            self.feed(
                app,
                self.packet(
                    app, host.MODE_RECORD, host.record_payload("x", "", "p", "")
                ),
            )
            self.assertTrue(self.c.usb_ready(app))
            if disconnect:
                self.c.usb_disconnect(app)
            else:
                self.c.usb_stop(app)
            self.assertFalse(self.c.usb_accept(app))
            self.assertEqual(self.c.usb_draft_password(app), b"")
            self.assertTrue(self.c.usb_wiped(app))
            self.assertTrue(self.c.usb_restored())

    def test_timeout_even_after_packet(self):
        app = self.create()
        self.feed(
            app,
            self.packet(app, host.MODE_RECORD, host.record_payload("x", "", "p", "")),
        )
        self.c.usb_advance(app, 60000)
        self.assertFalse(self.c.usb_accept(app))
        self.assertTrue(self.c.usb_wiped(app))
        self.assertEqual(self.c.usb_draft_password(app), b"")

    def test_requires_unlocked_new_record_context(self):
        for options in (
            {"unlocked": 0},
            {"master": 1},
            {"edit": 1, "password_only": 1},
        ):
            self.assertFalse(self.c.usb_start(self.create(**options)))

    def test_tampered_packet_closes_session(self):
        app = self.create()
        frame = bytearray(
            self.packet(app, host.MODE_RECORD, host.record_payload("x", "", "p", ""))
        )
        frame[-1] ^= 1
        self.feed(app, bytes(frame))
        self.assertFalse(self.c.usb_active(app))
        self.assertFalse(self.c.usb_accept(app))
        self.assertTrue(self.c.usb_wiped(app))
        self.assertTrue(self.c.usb_restored())


if __name__ == "__main__":
    unittest.main(verbosity=2)
