/* Air Mouse for Flipper Zero: sensor reading, Bluetooth, screen and settings around the core in aim.c. */
#include <furi.h>
#include <furi_hal_cortex.h>
#include <furi_hal_gpio.h>
#include <furi_hal_resources.h>
#include <furi_hal_bt.h>
#include <furi_hal_i2c.h>
#include <furi_hal_light.h>
#include <furi_hal_vibro.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <bt/bt_service/bt.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include <furi_hal_random.h>
#include "aim.h"
#include "aim_hid.h"
#include "aim_ui.h"

#define SET_PATH APP_DATA_PATH("aim.bin")
#define CMD_PATH APP_DATA_PATH("commands.txt")
#define BUS      (&furi_hal_i2c_handle_external)

typedef struct {
    Aim a, shot;
    FuriMutex* m; /* guards a */
    FuriSemaphore* drawn;
    FuriThread* motion;
    FuriHalBleProfileBase* bt_dev;
    volatile bool stop, link;
    volatile bool bt_ok, closing, quiet;
    uint32_t downs; /* links ended, as far as dealt with */
    FuriMutex* bt_m; /* held while bt_dev is in use */
    AimHidParams hp;
    volatile bool known; /* paired with it before */
    uint32_t adv_t; /* when it last began calling out */
    uint32_t join_t; /* joined then, keys still to be kept; 0: done */
} App;

/* ---- sensor ---- */
static bool wr(uint8_t ad, uint8_t reg, uint8_t v) {
    return furi_hal_i2c_write_reg_8(BUS, ad, reg, v, 5);
}
/* a sensor cut off halfway through a byte can hold the data line down: clock it free */
static void unstick(void) {
    furi_hal_gpio_write(&gpio_ext_pc0, true);
    furi_hal_gpio_write(&gpio_ext_pc1, true);
    furi_hal_gpio_init(&gpio_ext_pc1, GpioModeOutputOpenDrain, GpioPullUp, GpioSpeedLow);
    furi_hal_gpio_init(&gpio_ext_pc0, GpioModeOutputOpenDrain, GpioPullUp, GpioSpeedLow);
    for(int i = 0; i < 9; i++) {
        furi_hal_gpio_write(&gpio_ext_pc0, false);
        furi_delay_us(6);
        furi_hal_gpio_write(&gpio_ext_pc0, true);
        furi_delay_us(6);
    }
    furi_hal_gpio_write(&gpio_ext_pc1, false);
    furi_delay_us(6);
    furi_hal_gpio_write(&gpio_ext_pc1, true);
    furi_delay_us(6);
    furi_hal_gpio_init(&gpio_ext_pc0, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_init(&gpio_ext_pc1, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
}
static uint8_t sensor_start(uint8_t* who) {
    uint8_t ad = 0;
    furi_hal_i2c_acquire(BUS);
    for(uint8_t t = 0x68 << 1; t <= 0x69 << 1 && !ad; t += 2)
        if(furi_hal_i2c_is_device_ready(BUS, t, 5)) ad = t;
    if(ad) {
        wr(ad, 0x6B, 0x80); /* reset */
        furi_hal_i2c_release(BUS);
        furi_delay_ms(100);
        furi_hal_i2c_acquire(BUS);
        uint8_t v = 0;
        bool ok = wr(ad, 0x6B, 0x01) && wr(ad, 0x6C, 0x00); /* awake, all axes */
        ok = ok && furi_hal_i2c_read_reg_8(BUS, ad, 0x75, who, 5);
        ok = ok && wr(ad, 0x1A, 0x03) &&
             wr(ad, 0x19, 0x04); /* 41 Hz filter, 200 samples a second */
        ok = ok && wr(ad, 0x1B, 0x10) && wr(ad, 0x1C, 0x08); /* +-1000 deg/s, +-4 g */
        if(*who != 0x68) ok = ok && wr(ad, 0x1D, 0x03);
        ok = ok && furi_hal_i2c_read_reg_8(BUS, ad, 0x6B, &v, 5) && (v & 0x40) == 0;
        ok = ok && furi_hal_i2c_read_reg_8(BUS, ad, 0x1B, &v, 5) && v == 0x10;
        if(!ok) ad = 0;
    }
    furi_hal_i2c_release(BUS);
    if(!ad)
        unstick();
    else
        furi_delay_ms(50);
    return ad;
}
static bool sensor_read(uint8_t ad, int16_t v[7]) {
    uint8_t b[14];
    furi_hal_i2c_acquire(BUS);
    bool ok = furi_hal_i2c_read_mem(BUS, ad, 0x3B, b, sizeof(b), 6);
    furi_hal_i2c_release(BUS);
    for(int i = 0; i < 7; i++)
        v[i] = (int16_t)(b[i * 2] << 8 | b[i * 2 + 1]);
    return ok;
}

/* ---- reads the sensor and talks to the host, 100 times a second ---- */
static int32_t motion_thread(void* ctx) {
    App* app = ctx;
    uint8_t ad = 0, who = 0;
    int16_t v[7], old[7] = {0};
    int bad = 0, same = 0;
    int32_t credit = 0;
    uint32_t next = furi_get_tick(), hz = furi_hal_cortex_instructions_per_microsecond() * 1000000;
    uint32_t c0 = DWT->CYCCNT, retry = 0;
    while(!app->stop) {
        uint32_t c = DWT->CYCCNT;
        float dt = (float)(c - c0) / (float)hz;
        c0 = c;
        bool got = false;
        if(!ad) {
            if(furi_get_tick() - retry > 400 || !retry) {
                ad = sensor_start(&who);
                retry = furi_get_tick();
                if(!retry) retry = 1;
                bad = same = 0;
                c0 = DWT->CYCCNT;
            }
        } else {
            got = sensor_read(ad, v);
            bool dead = got && !v[0] && !v[1] && !v[2];
            same = got && !memcmp(v, old, sizeof(v)) ? same + 1 : 0;
            memcpy(old, v, sizeof(v));
            bad = got && !dead ? 0 : bad + 1;
            if(bad) got = false;
            if(bad > 10 ||
               same > 30) { /* wire came loose, or the chip restarted and fell asleep */
                ad = 0;
                got = false;
                retry = 0;
            }
        }

        AimMouse mr;
        AimKeys keys;
        uint16_t use = 0;
        uint8_t buzz = 0, code;
        bool send = false, send_use = false, send_keys = false;
        furi_mutex_acquire(app->bt_m, FuriWaitForever);
        uint8_t state = app->bt_dev ? aim_hid_link(&code) : LkIdle;
        /* a device it already knows often just encrypts and carries on, with no "paired" message: that counts as joined */
        bool link = app->bt_dev && !app->closing && !app->quiet &&
                    (app->link || ((app->hp.way == WayNone || app->known) && aim_hid_open()));
        if(link) app->known = true;
        uint32_t pace = aim_hid_interval_us();
        if(pace > 50000) pace = 50000;
        credit += (int32_t)(dt * 1e6f);
        if(credit > (int32_t)pace * 2) credit = pace * 2;
        furi_mutex_acquire(app->m, FuriWaitForever);
        aim_sensor(&app->a, ad != 0, who);
        app->a.link = state;
        app->a.link_code = state == LkIdle ? 0 : code;
        aim_conn(&app->a, link);
        aim_tick(&app->a, dt);
        if(got) {
            float g[3], acc[3];
            for(int i = 0; i < 3; i++) {
                acc[i] = v[i] / 8192.0f;
                g[i] = v[i + 4] * (3.14159265f / 180.0f / 32.8f);
            }
            aim_imu(&app->a, g, acc, dt);
        }
        if(link) {
            if(credit >= (int32_t)pace || aim_urgent(&app->a)) {
                send = aim_take(&app->a, &mr);
                credit = credit >= (int32_t)pace ? credit - (int32_t)pace : 0;
            }
            send_use = aim_take_use(&app->a, &use);
            send_keys = aim_take_keys(&app->a, &keys);
        }
        buzz = app->a.buzz;
        app->a.buzz = 0;
        if(!app->a.s.buzz) buzz = 0;
        uint32_t buzz_ms = buzz ? (app->a.s.buzz == 1 ? 6 : 10) * buzz : 0;
        furi_mutex_release(app->m);

        uint32_t t0 = furi_get_tick();
        if(send) aim_hid_mouse(app->bt_dev, &mr);
        if(send_keys) aim_hid_keys(app->bt_dev, &keys);
        if(send_use) aim_hid_media(app->bt_dev, use);
        furi_mutex_release(app->bt_m);
        if(furi_get_tick() - t0 > 6)
            credit =
                -(int32_t)pace * 2; /* its queue was full: let it empty, or the pointer lags */

        if(buzz_ms) { /* the motor barely gets going: a tick you feel but don't hear */
            furi_hal_vibro_on(true);
            furi_delay_ms(buzz_ms);
            furi_hal_vibro_on(false);
        }

        next += 10;
        uint32_t now = furi_get_tick();
        if((int32_t)(next - now) < 2) next = now + 2; /* always let the button timer run */
        furi_delay_until_tick(next);
    }
    return 0;
}

/* ---- screen and buttons ---- */
static void draw_cb(Canvas* canvas, void* ctx) {
    App* app = ctx;
    aim_draw(canvas, &app->shot, app->bt_ok);
    furi_semaphore_release(app->drawn);
}
static void input_cb(InputEvent* e, void* ctx) {
    App* app = ctx;
    static const uint8_t map[InputKeyMAX] = {
        [InputKeyUp] = KUp,
        [InputKeyDown] = KDown,
        [InputKeyRight] = KRight,
        [InputKeyLeft] = KLeft,
        [InputKeyOk] = KOk,
        [InputKeyBack] = KBack};
    int t;
    switch(e->type) {
    case InputTypePress:
        t = TPress;
        break;
    case InputTypeRelease:
        t = TRelease;
        break;
    case InputTypeShort:
        t = TShort;
        break;
    case InputTypeLong:
        t = TLong;
        break;
    default:
        return;
    }
    if(e->key >= InputKeyMAX) return;
    furi_mutex_acquire(app->m, FuriWaitForever);
    aim_key(&app->a, map[e->key], t);
    furi_mutex_release(app->m);
}
static void bt_cb(BtStatus status, void* ctx) {
    ((App*)ctx)->link = status == BtStatusConnected;
}
static bool settings(Storage* st, AimSet* s, bool save) {
    File* f = storage_file_alloc(st);
    bool ok = storage_file_open(
        f, SET_PATH, save ? FSAM_WRITE : FSAM_READ, save ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING);
    if(ok)
        ok = (save ? storage_file_write(f, s, sizeof(*s)) : storage_file_read(f, s, sizeof(*s))) ==
             sizeof(*s);
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

static void keys_path(char* out, size_t n, uint8_t id) {
    snprintf(out, n, APP_DATA_PATH(".dev%u.keys"), id);
}
/* The firmware saves pairings only up to the last spot that changed, so a file can lose its end: the host then still
 * joins, but the note that it wants to hear from the mouse is gone, and nothing moves. So the app keeps the whole of
 * the radio's memory. File: two root keys, then that memory. */
#define KEYS_MAGIC   0x18
#define KEYS_VERSION 1
#define KEYS_ROOT    sizeof(GapRootSecurityKeys)
static void
    ram_note(uint16_t what) { /* how much of the radio's memory is in use, and a checksum */
    uint8_t* ram;
    uint16_t len, end = 0;
    uint32_t sum = 0;
    furi_hal_bt_get_key_storage_buff(&ram, &len);
    furi_hal_bt_nvm_sram_sem_acquire();
    for(int i = 0; i < len; i++) {
        if(ram[i]) end = i + 1;
        sum = sum * 31 + ram[i];
    }
    furi_hal_bt_nvm_sram_sem_release();
    aim_log(what, end, sum & 0xFFFFFF);
}
static void log_save(Storage* st) {
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, APP_DATA_PATH("link_log.txt"), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char b[64];
        storage_file_write(f, "--- 2.8\n", 8);
        for(int i = 0, n; (n = aim_log_line(i, b, sizeof(b))) > 0; i++)
            storage_file_write(f, b, n);
    }
    storage_file_close(f);
    storage_file_free(f);
}
static bool keys_whole(uint8_t id) {
    char path[48];
    uint8_t magic, version, *ram;
    uint16_t len;
    size_t size;
    keys_path(path, sizeof(path), id);
    ram_note(0xA003);
    if(!saved_struct_get_metadata(path, &magic, &version, &size)) {
        aim_log(0xA004, 0, 0);
        return false;
    }
    aim_log(0xA004, version, size);
    if(magic != KEYS_MAGIC || version != KEYS_VERSION || size < KEYS_ROOT) return false;
    furi_hal_bt_get_key_storage_buff(&ram, &len);
    uint8_t* b = malloc(MAX(size, KEYS_ROOT + len));
    bool ok = saved_struct_load(path, b, size, KEYS_MAGIC, KEYS_VERSION);
    if(ok) {
        furi_hal_bt_nvm_sram_sem_acquire();
        memcpy(b + KEYS_ROOT, ram, len);
        furi_hal_bt_nvm_sram_sem_release();
        ok = saved_struct_save(path, b, KEYS_ROOT + len, KEYS_MAGIC, KEYS_VERSION);
    }
    free(b);
    return ok;
}
/* a device it has never met starts with keys of its own and an empty memory, not with everyone else's pairings */
static void keys_fresh(uint8_t id) {
    char path[48];
    uint8_t* ram;
    uint16_t len;
    keys_path(path, sizeof(path), id);
    furi_hal_bt_get_key_storage_buff(&ram, &len);
    uint8_t* b = malloc(KEYS_ROOT + len);
    memset(b, 0, KEYS_ROOT + len);
    furi_hal_random_fill_buf(b, KEYS_ROOT);
    saved_struct_save(path, b, KEYS_ROOT + len, KEYS_MAGIC, KEYS_VERSION);
    free(b);
}
/* the commands of one kind of device; writes the starter file the first time */
static void load_cmds(App* app, Storage* st, int type) {
    if(!storage_file_exists(st, CMD_PATH)) {
        File* f = storage_file_alloc(st);
        if(storage_file_open(f, CMD_PATH, FSAM_WRITE, FSOM_CREATE_NEW))
            storage_file_write(f, cmd_default_text, strlen(cmd_default_text));
        storage_file_close(f);
        storage_file_free(f);
    }
    Aim* tmp = malloc(sizeof(Aim));
    memset(tmp, 0, sizeof(Aim));
    CmdRead r = {type, 0};
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, CMD_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[64], line[160];
        size_t n = 0, got;
        while((got = storage_file_read(f, buf, sizeof(buf))) > 0)
            for(size_t i = 0; i < got; i++) {
                if(buf[i] != '\n') {
                    if(n < sizeof(line) - 1) line[n++] = buf[i];
                    continue;
                }
                line[n] = 0;
                n = 0;
                cmd_line(tmp, &r, line);
            }
        line[n] = 0;
        cmd_line(tmp, &r, line);
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_mutex_acquire(app->m, FuriWaitForever);
    memcpy(app->a.cmd, tmp->cmd, sizeof(tmp->cmd));
    app->a.cmds = tmp->cmds;
    furi_mutex_release(app->m);
    free(tmp);
}
/* a soft glow in the device's own colour when it connects */
static void glow(int type, int level) {
    static const uint8_t rgb[DvCount][3] = {
        {40, 40, 40},
        {40, 0, 50},
        {0, 60, 0},
        {70, 20, 0},
        {20, 60, 0},
        {0, 20, 70},
        {0, 50, 40},
        {60, 0, 20}};
    furi_hal_light_set(LightRed, rgb[type][0] * level / 10);
    furi_hal_light_set(LightGreen, rgb[type][1] * level / 10);
    furi_hal_light_set(LightBlue, rgb[type][2] * level / 10);
}
static bool dev_open(const Aim* a) { /* a device is picked, and it hasn't joined yet */
    return (a->scr == ScPair || (a->scr == ScSave && a->save == SvDone)) && !a->conn;
}
/* the link has ended: the radio has now written everything down, so keep it */
static void link_kept(App* app) {
    app->downs = aim_hid_downs();
    furi_delay_ms(500);
    ram_note(0xA009);
    if(!app->known || !keys_whole(app->hp.id)) return;
    furi_mutex_acquire(app->m, FuriWaitForever);
    aim_settled(&app->a, app->hp.id);
    furi_mutex_release(app->m);
}
/* a new pairing: end the link for a moment so that it's kept. False if the other side has to do it. */
static bool link_settle(App* app, Bt* bt) {
    uint32_t n = aim_hid_downs(), t0 = furi_get_tick();
    app->quiet = true;
    furi_delay_ms(60);
    aim_log(0xA00A, 1, n);
    bt_disconnect(bt);
    while(aim_hid_downs() == n && furi_get_tick() - t0 < 2500)
        furi_delay_ms(10);
    aim_log(0xA00B, aim_hid_downs() != n, furi_get_tick() - t0);
    return aim_hid_downs() != n;
}
/* Hang up, and wait until it has really happened: only then does the radio write down what the host asked to hear.
 * Leave sooner and a host that remembers asking, like Windows, joins again but hears nothing. */
static void hang_up(App* app, Bt* bt) {
    uint8_t code, st = aim_hid_link(&code);
    bool on = app->link || st == LkSeen || st == LkPairing || st == LkSecure;
    app->closing = true; /* nothing more goes out, and this link counts for no other device */
    uint32_t n = aim_hid_downs(), t0 = furi_get_tick();
    aim_log(0xA007, on, n);
    bt_disconnect(bt);
    while(on && aim_hid_downs() == n && furi_get_tick() - t0 < 6000)
        furi_delay_ms(10);
    aim_log(0xA008, aim_hid_downs() != n, furi_get_tick() - t0);
    if(aim_hid_downs() != app->downs)
        link_kept(app);
    else if(app->known && !on)
        keys_whole(app->hp.id);
}
static void link_stop(App* app, Bt* bt) {
    if(!app->bt_dev) return;
    bt_set_status_changed_callback(bt, NULL, NULL);
    hang_up(app, bt);
    furi_hal_bt_stop_advertising();
    app->link = false;
}
/* become the mouse that this one device knows; it then joins by itself, the others don't recognise it */
static void link_start(App* app, Bt* bt, const AimDev* d) {
    char path[48];
    furi_mutex_acquire(app->bt_m, FuriWaitForever);
    app->link = false;
    bool first = !app->bt_dev;
    app->bt_dev = NULL;
    furi_mutex_release(app->bt_m);
    if(first) {
        bt_disconnect(bt);
        furi_delay_ms(200); /* let the radio finish saving */
    }
    app->hp.id = d->id;
    app->hp.type = d->type;
    app->hp.way = d->way;
    app->known = d->known;
    strlcpy(app->hp.name, "Mouse ", sizeof(app->hp.name));
    aim_dev_name(d, app->hp.name + 6, sizeof(app->hp.name) - 6);
    keys_path(path, sizeof(path), d->id);
    aim_log(0xA001, d->id, d->known * 10 + d->way);
    if(!d->known) keys_fresh(d->id);
    bt_keys_storage_set_storage_path(bt, path);
    FuriHalBleProfileBase* dev = bt_profile_start(bt, aim_hid_profile, &app->hp);
    app->bt_ok = dev != NULL;
    ram_note(0xA002);
    if(!dev) return;
    bt_set_status_changed_callback(bt, bt_cb, app);
    furi_mutex_acquire(app->bt_m, FuriWaitForever);
    app->bt_dev = dev;
    app->closing = app->quiet = false;
    app->downs = aim_hid_downs();
    furi_mutex_release(app->bt_m);
    furi_hal_bt_start_advertising();
    app->adv_t = furi_get_tick();
}
/* After a minute the firmware calls out only every second or two, and Windows then takes ages to notice.
 * While nobody has joined, start afresh before that happens. */
static void link_keep_calling(App* app) {
    uint8_t code;
    if(!app->bt_dev || furi_get_tick() - app->adv_t < 40000) return;
    uint8_t st = aim_hid_link(&code);
    if(app->link || (st != LkIdle && st != LkLost && st != LkRefused)) return;
    furi_hal_bt_stop_advertising();
    furi_hal_bt_start_advertising();
    app->adv_t = furi_get_tick();
}

int32_t air_mouse_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->m = furi_mutex_alloc(FuriMutexTypeNormal);
    app->drawn = furi_semaphore_alloc(1, 0);
    app->bt_m = furi_mutex_alloc(FuriMutexTypeNormal);
    app->bt_ok = true;
    Storage* st = furi_record_open(RECORD_STORAGE);
    NotificationApp* notif = furi_record_open(RECORD_NOTIFICATION);
    AimSet s = {0};
    aim_init(&app->a, settings(st, &s, false) ? &s : NULL);
    app->shot = app->a;

    Bt* bt = furi_record_open(RECORD_BT);
    app->motion = furi_thread_alloc_ex("AimMotion", 3072, motion_thread, app);
    furi_thread_set_priority(app->motion, FuriThreadPriorityHigh);
    furi_thread_start(app->motion);

    ViewPort* vp = view_port_alloc();
    view_port_set_orientation(vp, ViewPortOrientationVerticalFlip);
    view_port_draw_callback_set(vp, draw_cb, app);
    view_port_input_callback_set(vp, input_cb, app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    bool run = true;
    int glowing = 0;
    bool was_on = false;
    while(run) {
        /* the last picture is finished before the next one is copied in */
        furi_mutex_acquire(app->m, FuriWaitForever);
        uint8_t req = app->a.req, dead = app->a.dead_id;
        app->a.req = 0;
        bool wake = app->a.wake;
        app->a.wake = false;
        s = app->a.s;
        AimDev dev = *app->a.d;
        app->shot = app->a;
        furi_mutex_release(app->m);
        app->shot.d = &app->shot.s.d[app->a.d - app->a.s.d];
        view_port_update(vp);
        furi_semaphore_acquire(app->drawn, 100);

        int g = app->shot.lock_t > 0 ? (int)(app->shot.lock_t * 10) + 1 : 0;
        if(g != glowing) glow(dev.type % DvCount, glowing = g);

        if(wake) notification_message(notif, &sequence_display_backlight_on);
        if(req & RqExit) run = false;
        if(run && req & (RqDrop | RqConnect)) link_stop(app, bt);
        if(req & RqClean) {
            char path[48];
            keys_path(path, sizeof(path), dead);
            storage_simply_remove(st, path);
        }
        if(run && req & RqConnect) {
            load_cmds(app, st, dev.type % DvCount);
            link_start(app, bt, &dev);
        }
        if(req & RqSave) settings(st, &s, true);
        if(run && app->bt_dev && !app->closing) {
            if(aim_hid_downs() != app->downs) {
                link_kept(app);
                app->quiet = false;
                furi_hal_bt_start_advertising();
                app->adv_t = furi_get_tick();
            } else if(
                req & RqSettle && app->shot.scr == ScSave && !link_settle(app, bt) &&
                app->a.scr == ScSave) {
                furi_mutex_acquire(app->m, FuriWaitForever);
                app->a.save = SvAsk;
                furi_mutex_release(app->m);
            } else if(app->quiet && app->shot.scr != ScSave)
                app->quiet = false; /* skipped */
        }
        if(run && dev_open(&app->shot)) link_keep_calling(app);
        if(app->shot.conn != was_on) aim_log(0xA006, app->shot.conn, app->link);
        if(app->shot.conn != was_on)
            app->join_t = (was_on = app->shot.conn) ? furi_get_tick() | 1 : 0;
        if(run && app->join_t && (int32_t)(furi_get_tick() - app->join_t) > 4000) {
            app->join_t = 0;
            keys_whole(app->hp.id);
        }
        furi_delay_ms(35);
    }
    if(glowing) glow(0, 0);

    app->stop = true;
    furi_thread_join(app->motion);
    furi_thread_free(app->motion);
    if(app->bt_dev) {
        if(app->a.conn) { /* never leave a button held down on the other side */
            AimMouse none = {0};
            AimKeys up = {0};
            aim_hid_mouse(app->bt_dev, &none);
            aim_hid_media(app->bt_dev, 0);
            aim_hid_keys(app->bt_dev, &up);
            furi_delay_ms(80);
        }
        bt_set_status_changed_callback(bt, NULL, NULL);
    }
    if(app->bt_dev) {
        hang_up(app, bt);
        bt_keys_storage_set_default_path(bt);
        bt_profile_restore_default(bt);
    }
    furi_record_close(RECORD_BT);

    view_port_enabled_set(vp, false);
    gui_remove_view_port(gui, vp);
    furi_record_close(RECORD_GUI);
    view_port_free(vp);

    settings(st, &app->a.s, true);
    log_save(st);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_semaphore_free(app->drawn);
    furi_mutex_free(app->m);
    furi_mutex_free(app->bt_m);
    free(app);
    return 0;
}
