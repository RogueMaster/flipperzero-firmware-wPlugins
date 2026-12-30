#include "telegram.h"

#include "../drivers/engine/driver.h"
#include "../drivers/europe/qundis/qundis_walkby.h"
#include "../protocol/wmbus_app_layer.h"
#include "../protocol/wmbus_ell.h"
#include "../protocol/wmbus_manuf.h"
#include "../protocol/wmbus_tpl_crypto.h"

#include <stdio.h>
#include <string.h>

/* An L byte of 255 and the bytes the slicer may add; see WMBUS_MAX_FRAME. */
#define BUF_LEN 290

/* Two layers at most are opened one after the other (ELL, TPL, compact
 * expansion reads one buffer and writes the other). */
static uint8_t s_a[BUF_LEN], s_b[BUF_LEN];

static bool in_buf(const uint8_t* p, const uint8_t* buf) {
    return p >= buf && p < buf + BUF_LEN;
}

static void locked_text(const WmbusLinkFrame* link, bool key_found, char* text, size_t cap) {
    char mode[12];
    if(link->enc_mode == WMBUS_ENC_ELL_CTR)
        snprintf(mode, sizeof(mode), "ELL CTR");
    else
        snprintf(mode, sizeof(mode), "mode %u", link->enc_mode);
    if(link->enc_mode != WMBUS_ENC_ELL_CTR && link->enc_mode != 5 && link->enc_mode != 7) {
        snprintf(text, cap, "Locked (%s)\nMode not supported\n", mode);
        return;
    }
    snprintf(
        text,
        cap,
        "Locked (%s)\n%s",
        mode,
        key_found ? "Key found, decrypt failed\nWrong key? OK: edit\n" :
                    "No key on file\nOK: enter key\n");
}

/* Name the meter of a long TPL header in a "Meter" row, when it is not the
 * sender of the frame, which the meter table is keyed by. It goes after the
 * first row: the reading leads, and the row is not lost when a long text
 * is cut for the meter table. After the hints of a locked telegram, where
 * it tells whose key is needed. */
static void add_meter_row(
    const WmbusLinkFrame* link,
    const WmbusTelegram* tg,
    bool locked,
    char* text,
    size_t cap) {
    const WmbusTplAddr* a = &tg->inner;
    if(!tg->has_inner || (a->M == link->M && a->id == link->id)) return;
    char m[4], row[24];
    wmbus_manuf_decode(a->M, m);
    size_t n = (size_t)snprintf(row, sizeof(row), "Meter  %s %08lX\n", m, (unsigned long)a->id);
    size_t len = strlen(text), at = len;
    if(!locked) {
        const char* nl = strchr(text, '\n');
        if(nl) nl = strchr(nl + 1, '\n');
        if(nl) at = (size_t)(nl + 1 - text);
    }
    /* A long text gives up its last rows for this one. */
    while(len + n >= cap && len > at)
        do
            len--;
        while(len > at && text[len - 1] != '\n');
    text[len] = 0;
    if(at == 0 || text[at - 1] != '\n' || len + n >= cap) return;
    memmove(text + at + n, text + at, len - at + 1);
    memcpy(text + at, row, n);
}

/* The key of the sender, else that of the meter the long TPL header names
 * (wmbusmeters goes by the latter, so keys.csv may list it). */
static bool find_key(
    const WmbusLinkFrame* link,
    const WmbusTelegram* tg,
    WmbusKeyLookup lookup,
    void* ctx,
    uint8_t key[16]) {
    return lookup(ctx, link->M, link->id, key) ||
           (tg->has_inner && lookup(ctx, tg->inner.M, tg->inner.id, key));
}

/* Extended Link Layer (CI 0x8C..0x8F, e.g. Kamstrup MULTICAL 21): strip the
 * header, decrypt AES-CTR when the SN says so, check the payload CRC, and go on
 * with the TPL inside. False when the ELL stays closed. `key` and *key_found
 * are set for an encrypted one with a key on file. */
static bool open_ell(
    WmbusLinkFrame* link,
    WmbusKeyLookup lookup,
    void* ctx,
    uint8_t key[16],
    bool* key_found) {
    bool ctr = link->enc_mode == WMBUS_ENC_ELL_CTR;
    if(ctr && lookup) *key_found = lookup(ctx, link->M, link->id, key);
    if(ctr && !*key_found) return false;
    const uint8_t* inner = NULL;
    size_t inner_len = 0;
    if(!wmbus_ell_unwrap(link, *key_found ? key : NULL, s_a, sizeof(s_a), &inner, &inner_len))
        return false;
    wmbus_link_enter_ell(link, inner, inner_len);
    return true;
}

void wmbus_telegram_open(
    WmbusLinkFrame* link,
    WmbusKeyLookup lookup,
    void* lookup_ctx,
    WmbusCompactCache* compact,
    WmbusTelegram* out) {
    memset(out, 0, sizeof(*out));

    uint8_t key[16];
    bool was_ell = link->is_ell, ell_ok = !was_ell;

    /* What is inside an ELL is a TPL of its own, which may be encrypted
     * too (e.g. Ebeco 500: CI 0x8C, then mode 5). */
    if(was_ell) {
        bool ctr = link->enc_mode == WMBUS_ENC_ELL_CTR;
        out->encrypted = ctr;
        ell_ok = open_ell(link, lookup, lookup_ctx, key, &out->key_found);
        out->dec_ok = ctr && ell_ok;
    }

    /* Read now: the ELL payload `link` points into is overwritten when a
     * compact frame is expanded. */
    out->has_inner = wmbus_link_tpl_addr(link, &out->inner);
    out->drv = (WmbusDriverAddr){link->M, link->version, link->medium};

    const uint8_t* plain = link->apdu;
    size_t plain_len = link->apdu_len;

    /* OMS security modes 5 (AES-CBC, static IV) and 7 (AES-CBC, CMAC-
     * derived key): decrypt and verify the 2F 2F filler (Sanxing has its own
     * check, see wmbus_tpl_crypto.c). Any other mode
     * stays locked. */
    bool tpl_dec = false;
    size_t enc_end = 0; /* end of the decrypted part of `plain` */
    if(ell_ok && link->enc_mode != 0 && link->enc_mode != WMBUS_ENC_ELL_CTR) {
        out->encrypted = true;
        if(!out->key_found && lookup && (link->enc_mode == 5 || link->enc_mode == 7))
            out->key_found = find_key(link, out, lookup, lookup_ctx, key);
        if(out->key_found)
            tpl_dec = wmbus_tpl_decrypt(link, key, s_b, sizeof(s_b), &plain, &plain_len, &enc_end);
        if(!tpl_dec) {
            plain = link->apdu;
            plain_len = link->apdu_len;
        }
        out->dec_ok = tpl_dec;
    } else if(ell_ok && qundis_walkby_is_encrypted(link)) {
        /* No TPL header, but an encrypted block among the records. Once it is
         * open, the telegram goes to the driver like one sent in clear. */
        link->enc_mode = 5;
        out->encrypted = true;
        if(!out->key_found && lookup)
            out->key_found = find_key(link, out, lookup, lookup_ctx, key);
        out->dec_ok = out->key_found && qundis_walkby_decrypt(link, key, s_b, sizeof(s_b));
        if(out->dec_ok) plain = s_b;
    }
    memset(key, 0, sizeof(key));

    out->ci = link->ci;
    out->data = plain;
    out->len = plain_len;

    if(out->encrypted && !out->dec_ok) {
        out->state = WmbusTelegramLocked;
        return;
    }
    if(!ell_ok) {
        out->state = WmbusTelegramBadEll;
        return;
    }
    if(!plain || !plain_len) return; /* WmbusTelegramEmpty */

    /* The records: after the TPL decrypt they start at `plain`; in clear
     * the TPL header of the CI comes first. */
    uint8_t ci = link->ci;
    size_t hdr = tpl_dec ? 0 : wmbus_tpl_header_len(ci, plain, plain_len);
    const uint8_t* rec = plain + hdr;
    size_t rec_len = plain_len - hdr;
    /* The raw view shows the records as received: compact data stays so. */
    out->data = rec;
    out->len = rec_len;
    out->oms_only = tpl_dec;
    out->tpl_len = hdr;

    /* Compact frames: rebuild the full record stream from a built-in or
     * learned format, checked by its data CRC; full frames teach the cache
     * their format. */
    if(wmbus_ci_is_compact(ci)) {
        uint16_t cm = link->M;
        uint8_t cmed = link->medium;
        /* CI 0x73: the long TPL header names the meter (wmbusmeters
         * parse_TPL_73 looks the format up by its M and type). */
        if(ci == 0x73 && link->tpl_long) {
            cm = (uint16_t)(link->apdu[4] | (link->apdu[5] << 8));
            cmed = link->apdu[7];
        }
        uint8_t* full = in_buf(rec, s_b) ? s_a : s_b;
        size_t full_len = 0;
        out->compact = wmbus_compact_expand(
            compact,
            cm,
            cmed,
            rec,
            rec_len,
            tpl_dec ? enc_end : 0,
            full,
            BUF_LEN,
            &full_len,
            &out->compact_sig);
        if(out->compact != WmbusCompactOk) {
            out->state = WmbusTelegramNoFormat;
            return;
        }
        rec = full;
        rec_len = full_len;
        out->expanded = true;
    } else if(ci == 0x78 || ci == 0x7A || ci == 0x72) {
        wmbus_compact_learn(compact, link->M, link->medium, rec, rec_len);
    }
    out->rec = rec;
    out->rec_len = rec_len;
    out->state = WmbusTelegramOpen;
}

void wmbus_telegram_restore_inner(WmbusMeter* m, WmbusKeyLookup lookup, void* lookup_ctx) {
    if(m->medium != 0x37) return;
    const MeterFrame* f = &m->frames[meter_has_clear(m) ? MeterKindClear : MeterKindEncrypted];
    WmbusLinkFrame link;
    if(!wmbus_link_parse(f->data, f->len, &link)) return;
    if(link.is_ell) {
        uint8_t key[16];
        bool key_found = false;
        open_ell(&link, lookup, lookup_ctx, key, &key_found);
        memset(key, 0, sizeof(key));
    }
    WmbusTplAddr inner;
    if(wmbus_link_tpl_addr(&link, &inner)) m->inner_medium = inner.medium;
}

const char* wmbus_telegram_model(const WmbusTelegram* tg, const WmbusDriverApi* drivers) {
    return drivers->model_name(tg->drv.manuf, tg->drv.version, tg->drv.medium);
}

bool wmbus_telegram_other_pack(
    const WmbusTelegram* tg,
    const WmbusDriverApi* drivers,
    uint16_t* inner_manuf) {
    const uint16_t named = tg->has_inner ? tg->inner.M : 0;
    if(*inner_manuf ? named == *inner_manuf : !named || wmbus_telegram_model(tg, drivers))
        return false;
    *inner_manuf = named;
    return true;
}

void wmbus_telegram_try_inner(WmbusTelegram* tg, const WmbusDriverApi* drivers) {
    const WmbusTplAddr* a = &tg->inner;
    if(!tg->has_inner || !drivers->model_name(a->M, a->version, a->medium)) return;
    tg->drv = (WmbusDriverAddr){a->M, a->version, a->medium};
    tg->by_inner = true;
}

/* The full link context: drivers like Diehl PRIOS need the meter ID and CI byte
 * for their keystream, and the engine keeps proprietary payloads no driver
 * claims away from the walker (a hex dump). `ctx` may point into `a_raw`. */
static void driver_ctx(
    const WmbusLinkFrame* link,
    const WmbusTelegram* tg,
    const WmbusDriverApi* drivers,
    WmbusDecodeCtx* ctx,
    uint8_t a_raw[6]) {
    const uint8_t* plain = tg->data - tg->tpl_len;
    if(tg->expanded) {
        /* The rebuilt records go to the driver as the full CI, with the
         * TPL header of the compact frame. */
        drivers->ctx_init(ctx, link, 0x78, tg->rec, tg->rec_len);
        ctx->ci = wmbus_ci_full_of(tg->ci);
        ctx->tpl = tg->tpl_len ? plain : NULL;
        ctx->tpl_len = tg->tpl_len;
    } else {
        drivers->ctx_init(ctx, link, tg->ci, plain, tg->tpl_len + tg->len);
    }
    const WmbusTplAddr* a = &tg->inner;
    if(tg->by_inner) {
        for(int i = 0; i < 4; i++)
            a_raw[i] = (uint8_t)(a->id >> (8 * i));
        a_raw[4] = a->version;
        a_raw[5] = a->medium;
        ctx->manuf = a->M;
        ctx->id = a->id;
        ctx->version = a->version;
        ctx->medium = a->medium;
        ctx->a_raw = a_raw;
    }
}

void wmbus_telegram_text(
    const WmbusLinkFrame* link,
    const WmbusTelegram* tg,
    const WmbusDriverApi* drivers,
    char* text,
    size_t cap) {
    if(cap == 0) return;
    text[0] = 0;
    switch(tg->state) {
    case WmbusTelegramEmpty:
        return;
    case WmbusTelegramLocked:
        /* Honest status line: never values from a locked telegram. */
        locked_text(link, tg->key_found, text, cap);
        add_meter_row(link, tg, true, text, cap);
        return;
    case WmbusTelegramBadEll:
        snprintf(text, cap, "Bad ELL frame\nCRC  mismatch\n");
        return;
    case WmbusTelegramNoFormat:
        wmbus_compact_render_fail(tg->compact, link->M, link->medium, tg->compact_sig, text, cap);
        break;
    case WmbusTelegramOpen:
        if(!drivers) return;
        if(tg->oms_only) {
            /* A decrypted payload is OMS-standard by definition; manufacturer
             * drivers only apply to telegrams without TPL encryption. */
            size_t pos = (size_t)snprintf(text, cap, "Decrypted OK\n");
            if(pos < cap) {
                /* Rows of the driver's own: fewer of the walker's before them,
                 * as in the engine. */
                bool own = drivers->notes(
                    tg->drv.manuf,
                    tg->drv.version,
                    tg->drv.medium,
                    tg->rec,
                    tg->rec_len,
                    text + pos,
                    cap - pos);
                pos += drivers->render(
                    tg->rec,
                    tg->rec_len,
                    text + pos,
                    cap - pos,
                    own ? WMBUS_APP_ROWS_BEFORE_OWN : WMBUS_APP_ROWS);
            }
            if(pos < cap)
                drivers->notes(
                    tg->drv.manuf,
                    tg->drv.version,
                    tg->drv.medium,
                    tg->rec,
                    tg->rec_len,
                    text + pos,
                    cap - pos);
            break;
        }
        WmbusDecodeCtx ctx;
        uint8_t a_raw[6];
        driver_ctx(link, tg, drivers, &ctx, a_raw);
        drivers->decode_ctx(&ctx, text, cap);
        break;
    }
    add_meter_row(link, tg, false, text, cap);
}

bool wmbus_telegram_litres(
    const WmbusLinkFrame* link,
    const WmbusTelegram* tg,
    const WmbusDriverApi* drivers,
    char* scratch,
    size_t cap,
    uint32_t* litres) {
    if(tg->state != WmbusTelegramOpen) return false;
    WmbusDecodeCtx ctx;
    uint8_t a_raw[6];
    if(tg->oms_only) /* as in wmbus_telegram_text */
        ctx = (WmbusDecodeCtx){
            .manuf = tg->drv.manuf,
            .version = tg->drv.version,
            .medium = tg->drv.medium,
            .apdu = tg->rec,
            .apdu_len = tg->rec_len};
    else
        driver_ctx(link, tg, drivers, &ctx, a_raw);
    return drivers->litres(&ctx, tg->oms_only, scratch, cap, litres);
}
