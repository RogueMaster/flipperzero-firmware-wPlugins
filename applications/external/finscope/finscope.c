#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_usb_cdc.h>
#include <gui/gui.h>
#include <cli/cli_vcp.h>
#include <stm32wbxx.h>

#define VCP_CH      0
#define PKT         64
#define MAX_RECORDS 10000
#define MAX_DUR_MS  1000
#define MAX_SAMPLES 8192
#define ANALOG_HZ   20000

typedef enum {
    EvtRx = (1 << 0),
    EvtStop = (1 << 1),
} WorkerEvt;

typedef struct {
    Gui* gui;
    ViewPort* vp;
    FuriMessageQueue* input_q;
    FuriThread* worker;
    FuriSemaphore* tx_sem;
    CliVcp* cli_vcp;
    uint8_t* lv;
    uint32_t* ts;
    uint16_t* mv;
    uint32_t max_records;
    uint32_t max_samples;
    volatile uint32_t last_n;
    volatile uint32_t captures;
    volatile bool busy;
} App;

static const GpioPin* const gpios[] = {
    &gpio_ext_pc0,
    &gpio_ext_pc1,
    &gpio_ext_pc3,
    &gpio_ext_pb2,
    &gpio_ext_pb3,
    &gpio_ext_pa4,
    &gpio_ext_pa6,
    &gpio_ext_pa7};

static inline uint8_t levels_get(void) {
    uint32_t a = GPIOA->IDR, b = GPIOB->IDR, c = GPIOC->IDR;
    return (uint8_t)((a & 0xC0) | ((a & 0x10) << 1) | ((b & 0x0C) << 1) | ((c & 0x08) >> 1) |
                     (c & 0x03));
}

static void cdc_tx_done(void* ctx) {
    App* app = ctx;
    furi_semaphore_release(app->tx_sem);
}
static void cdc_rx(void* ctx) {
    App* app = ctx;
    furi_thread_flags_set(furi_thread_get_id(app->worker), EvtRx);
}
static void cdc_state(void* ctx, CdcState s) {
    UNUSED(ctx);
    UNUSED(s);
}
static void cdc_ctrl(void* ctx, CdcCtrlLine l) {
    UNUSED(ctx);
    UNUSED(l);
}
static void cdc_cfg(void* ctx, struct usb_cdc_line_coding* c) {
    UNUSED(ctx);
    UNUSED(c);
}
static CdcCallbacks cdc_cb = {
    .tx_ep_callback = cdc_tx_done,
    .rx_ep_callback = cdc_rx,
    .state_callback = cdc_state,
    .ctrl_line_callback = cdc_ctrl,
    .config_callback = cdc_cfg,
};

static void usb_send(App* app, const uint8_t* data, size_t len) {
    static uint8_t pkt[PKT];
    while(len) {
        size_t n = len > PKT ? PKT : len;
        memcpy(pkt, data, n);
        if(furi_semaphore_acquire(app->tx_sem, 500) != FuriStatusOk) return;
        furi_hal_cdc_send(VCP_CH, pkt, n);
        data += n;
        len -= n;
    }
}

typedef struct {
    App* app;
    uint8_t buf[PKT];
    size_t n;
    size_t total;
} Out;
static void out_flush(Out* o) {
    if(o->n) usb_send(o->app, o->buf, o->n);
    o->n = 0;
}
/* A reply must not end on a full 64-byte packet: the host would wait for more. */
static void out_end(Out* o) {
    if(o->total % PKT == 0) {
        uint8_t z = 0;
        o->buf[o->n++] = z;
    }
    out_flush(o);
}
static void out_put(Out* o, const void* d, size_t len) {
    const uint8_t* p = d;
    while(len--) {
        o->total++;
        o->buf[o->n++] = *p++;
        if(o->n == PKT) out_flush(o);
    }
}
static void out_u32(Out* o, uint32_t v) {
    uint8_t b[4] = {v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF, (v >> 24) & 0xFF};
    out_put(o, b, 4);
}
static void out_u16(Out* o, uint16_t v) {
    uint8_t b[2] = {v & 0xFF, v >> 8};
    out_put(o, b, 2);
}

static FuriHalAdcChannel pa7_channel(void) {
    for(size_t i = 0; i < gpio_pins_count; i++)
        if(gpio_pins[i].pin == &gpio_ext_pa7) return gpio_pins[i].channel;
    return FuriHalAdcChannelNone;
}

static void do_capture(App* app, uint8_t mask, uint32_t dur_ms, uint32_t want, bool analog) {
    if(dur_ms == 0) dur_ms = 1;
    if(dur_ms > MAX_DUR_MS) dur_ms = MAX_DUR_MS;
    if(want == 0 || want > app->max_records) want = app->max_records;
    const uint32_t hz = SystemCoreClock;
    const uint32_t limit = (hz / 1000) * dur_ms;
    uint8_t* lv = app->lv;
    uint32_t* ts = app->ts;
    uint32_t n = 0, total;
    uint16_t* mv = app->mv;
    uint32_t a = 0, period = 0, next = 0;
    FuriHalAdcHandle* adc = NULL;
    const FuriHalAdcChannel ch = pa7_channel();

    if(analog) mask &= 0x7F;
    if(analog && app->max_samples && ch != FuriHalAdcChannelNone) {
        period = hz / ANALOG_HZ;
        uint32_t spread = (limit + app->max_samples - 1) / app->max_samples;
        if(spread > period) period = spread;
        furi_hal_gpio_init(&gpio_ext_pa7, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
        adc = furi_hal_adc_acquire();
        furi_hal_adc_configure_ex(
            adc,
            FuriHalAdcScale2500,
            FuriHalAdcClockSync64,
            FuriHalAdcOversampleNone,
            FuriHalAdcSamplingtime24_5);
    }

    app->busy = true;
    FURI_CRITICAL_ENTER();
    const uint32_t start = DWT->CYCCNT;
    uint8_t prev = levels_get();
    lv[n] = prev;
    ts[n++] = 0;
    while(1) {
        uint8_t cur = levels_get();
        uint32_t t = DWT->CYCCNT - start;
        if((cur ^ prev) & mask) {
            lv[n] = cur;
            ts[n++] = t;
            prev = cur;
            if(n >= want) {
                total = t;
                break;
            }
        }
        if(adc && t >= next && a < app->max_samples) {
            mv[a++] = furi_hal_adc_read(adc, ch);
            next += period;
        }
        if(t >= limit) {
            total = t;
            break;
        }
    }
    FURI_CRITICAL_EXIT();
    app->busy = false;

    if(adc) {
        for(uint32_t i = 0; i < a; i++)
            mv[i] = (uint16_t)furi_hal_adc_convert_to_voltage(adc, mv[i]);
        furi_hal_adc_release(adc);
        furi_hal_gpio_init(&gpio_ext_pa7, GpioModeInput, GpioPullNo, GpioSpeedVeryHigh);
    }

    Out o = {.app = app, .n = 0, .total = 0};
    out_put(&o, "FLAD", 4);
    out_u32(&o, n);
    out_u32(&o, hz);
    out_u32(&o, total);
    for(uint32_t i = 0; i < n; i++) {
        out_put(&o, &lv[i], 1);
        out_u32(&o, ts[i]);
    }
    if(analog) {
        out_put(&o, "FLAA", 4);
        out_u32(&o, a);
        out_u32(&o, period);
        for(uint32_t i = 0; i < a; i++)
            out_u16(&o, mv[i]);
    }
    out_end(&o);
    app->last_n = n;
    app->captures++;
}

static void send_id(App* app) {
    Out o = {.app = app, .n = 0, .total = 0};
    out_put(&o, "FLA1", 4);
    uint8_t ver = 2;
    out_put(&o, &ver, 1);
    out_u32(&o, SystemCoreClock);
    uint8_t m[2] = {app->max_records & 0xFF, (app->max_records >> 8) & 0xFF};
    out_put(&o, m, 2);
    out_end(&o);
}

static int32_t worker(void* ctx) {
    App* app = ctx;
    uint8_t buf[PKT * 2];
    size_t have = 0;
    while(1) {
        uint32_t ev = furi_thread_flags_wait(EvtRx | EvtStop, FuriFlagWaitAny, FuriWaitForever);
        if(ev & FuriFlagError) continue;
        if(ev & EvtStop) break;
        if(ev & EvtRx) {
            int32_t len = furi_hal_cdc_receive(VCP_CH, buf + have, PKT);
            if(len > 0) have += len;
            while(have >= 8) {
                if(buf[0] != 'F' || buf[1] != 'L') {
                    memmove(buf, buf + 1, --have);
                    continue;
                }
                uint8_t* f = buf;
                if(f[2] == 'I') {
                    send_id(app);
                } else if(f[2] == 'C' || f[2] == 'A') {
                    do_capture(app, f[3], f[4] | (f[5] << 8), f[6] | (f[7] << 8), f[2] == 'A');
                }
                memmove(buf, buf + 8, have - 8);
                have -= 8;
            }
            if(have > PKT) have = 0;
        }
    }
    return 0;
}

static void draw_cb(Canvas* c, void* ctx) {
    App* app = ctx;
    char s[48];
    canvas_clear(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 11, "Finscope");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 22, "Open the Finscope page");
    canvas_draw_str(c, 2, 32, "finscope.talaluev.me");
    snprintf(s, sizeof(s), "Captures: %lu", (unsigned long)app->captures);
    canvas_draw_str(c, 2, 42, s);
    snprintf(s, sizeof(s), "Last: %lu events", (unsigned long)app->last_n);
    canvas_draw_str(c, 2, 52, s);
    canvas_draw_str(c, 2, 62, "C0=16 C1=15 C3=7 GND=18");
}
static void input_cb(InputEvent* e, void* ctx) {
    furi_message_queue_put((FuriMessageQueue*)ctx, e, 0);
}

int32_t finscope_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    /* malloc crashes instead of returning NULL, so size the buffers by the free heap. */
    if(memmgr_heap_get_max_free_block() > MAX_SAMPLES * 2 + 32 * 1024) {
        app->max_samples = MAX_SAMPLES;
        app->mv = malloc(MAX_SAMPLES * 2);
    }
    size_t free_blk = memmgr_heap_get_max_free_block();
    size_t budget = free_blk > 24 * 1024 + 5 * 1000 ? free_blk - 24 * 1024 : 5 * 1000;
    app->max_records = budget / 5;
    if(app->max_records > MAX_RECORDS) app->max_records = MAX_RECORDS;
    app->ts = aligned_malloc(app->max_records * 4, 4);
    app->lv = malloc(app->max_records);

    for(size_t i = 0; i < COUNT_OF(gpios); i++)
        furi_hal_gpio_init(gpios[i], GpioModeInput, GpioPullNo, GpioSpeedVeryHigh);

    app->tx_sem = furi_semaphore_alloc(1, 1);
    app->input_q = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->worker = furi_thread_alloc_ex("FinscopeWorker", 2048, worker, app);
    furi_thread_start(app->worker);

    app->cli_vcp = furi_record_open(RECORD_CLI_VCP);
    cli_vcp_disable(app->cli_vcp);
    furi_hal_usb_unlock();
    furi_check(furi_hal_usb_set_config(&usb_cdc_single, NULL));
    furi_hal_cdc_set_callbacks(VCP_CH, &cdc_cb, app);

    app->gui = furi_record_open(RECORD_GUI);
    app->vp = view_port_alloc();
    view_port_draw_callback_set(app->vp, draw_cb, app);
    view_port_input_callback_set(app->vp, input_cb, app->input_q);
    gui_add_view_port(app->gui, app->vp, GuiLayerFullscreen);

    InputEvent e;
    while(1) {
        if(furi_message_queue_get(app->input_q, &e, 200) == FuriStatusOk) {
            if(e.key == InputKeyBack && e.type == InputTypeShort) break;
        }
        view_port_update(app->vp);
    }

    gui_remove_view_port(app->gui, app->vp);
    view_port_free(app->vp);
    furi_record_close(RECORD_GUI);

    furi_hal_cdc_set_callbacks(VCP_CH, NULL, NULL);
    furi_thread_flags_set(furi_thread_get_id(app->worker), EvtStop);
    furi_thread_join(app->worker);
    furi_thread_free(app->worker);
    cli_vcp_enable(app->cli_vcp);
    furi_record_close(RECORD_CLI_VCP);

    for(size_t i = 0; i < COUNT_OF(gpios); i++)
        furi_hal_gpio_init(gpios[i], GpioModeAnalog, GpioPullNo, GpioSpeedLow);

    furi_message_queue_free(app->input_q);
    furi_semaphore_free(app->tx_sem);
    free(app->lv);
    free(app->mv);
    aligned_free(app->ts);
    free(app);
    return 0;
}
