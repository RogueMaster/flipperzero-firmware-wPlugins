/* File Manager Pro - Receive from Phone: wire protocol and receive state machine.
 *
 * Transport-agnostic on purpose: the BLE link (fmp_share_ble.c) and the host
 * test fake (tests/fake_share_link.c) only have to move bytes.
 *
 * Frame layout (little endian):
 *   'F' 'M' | type u8 | len u16 | payload[len] | crc16 u16
 * The CRC is CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over
 * type..payload. The phone sends INFO (one file offered), DATA (at most 128
 * file bytes), END (size + FNV-1a 64 hash) and CANCEL; the Flipper only
 * answers with short control frames: ACCEPT, ACK (bytes received so far),
 * DONE (verdict) or CANCEL. Everything is stop-and-wait: the phone sends one
 * frame and waits for the Flipper's reply before sending the next.
 */
#include "fmp.h"

#include <stdlib.h>
#include <string.h>

#define FMP_SHARE_HDR 5

/* ------------------------------------------------------------------------- */
/* Frame helpers                                                             */
/* ------------------------------------------------------------------------- */

uint16_t fmp_share_crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for(size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for(uint8_t b = 0; b < 8; b++) {
            if(crc & 0x8000)
                crc = (uint16_t)((crc << 1) ^ 0x1021);
            else
                crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void fmp_share_put_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static void fmp_share_put_u64(uint8_t* p, uint64_t v) {
    for(uint8_t i = 0; i < 8; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static uint16_t fmp_share_get_u16(const uint8_t* p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint64_t fmp_share_get_u64(const uint8_t* p) {
    uint64_t v = 0;
    for(uint8_t i = 0; i < 8; i++)
        v |= (uint64_t)p[i] << (8 * i);
    return v;
}

static void fmp_share_frame_begin(FmpShare* s, uint8_t type) {
    s->tx_frame[0] = 'F';
    s->tx_frame[1] = 'M';
    s->tx_frame[2] = type;
    s->tx_len = FMP_SHARE_HDR; /* payload bytes are appended from here */
}

/* Seals the frame: fills in the payload length and appends the CRC. */
static void fmp_share_frame_finish(FmpShare* s) {
    uint16_t plen = (uint16_t)(s->tx_len - FMP_SHARE_HDR);
    fmp_share_put_u16(&s->tx_frame[3], plen);
    uint16_t crc = fmp_share_crc16(&s->tx_frame[2], (size_t)3 + plen);
    fmp_share_put_u16(&s->tx_frame[s->tx_len], crc);
    s->tx_len = (uint16_t)(s->tx_len + 2);
}

/* Queues a short control frame for the phone; the transfer continues in
 * `next` once the transport has accepted it. */
static void
    fmp_share_reply(FmpShare* s, uint8_t type, const uint8_t* payload, uint16_t len, uint8_t next) {
    fmp_share_frame_begin(s, type);
    if(len && payload) memcpy(&s->tx_frame[FMP_SHARE_HDR], payload, len);
    s->tx_len = (uint16_t)(FMP_SHARE_HDR + len);
    fmp_share_frame_finish(s);
    s->frame_ready = 1;
    s->reply_next = next;
    s->phase = FmpShareReply;
}

/* ------------------------------------------------------------------------- */
/* State helpers                                                             */
/* ------------------------------------------------------------------------- */

/* Reply-frame, receive-ring, parser and path buffers live on the heap only
 * while the phone screen is open: about a kilobyte that a browsing session
 * never needs (the 432-byte send chunk buffer of the old Send feature is gone). */
static bool fmp_share_buffers_ensure(FmpShare* s) {
    if(!s->tx_frame) s->tx_frame = fmp_zalloc(FMP_SHARE_TX_MAX);
    if(!s->ring) s->ring = fmp_zalloc(FMP_SHARE_RX_RING);
    if(!s->rx_buf) s->rx_buf = fmp_zalloc(FMP_SHARE_PHONE_FRAME_MAX);
    if(!s->rx) s->rx = fmp_zalloc(sizeof(FmpShareRx));
    if(s->tx_frame && s->ring && s->rx_buf && s->rx) return true;
    free(s->tx_frame);
    free(s->ring);
    free(s->rx_buf);
    free(s->rx);
    s->tx_frame = NULL;
    s->ring = NULL;
    s->rx_buf = NULL;
    s->rx = NULL;
    return false;
}

static void fmp_share_close_file(FmpShare* s) {
    if(!s->file) return;
    storage_file_close(s->file);
    storage_file_free(s->file);
    s->file = NULL;
}

/* Closes the file in progress and removes the half-written copy. */
static void fmp_share_discard_file(FmpApp* app) {
    FmpShare* s = &app->share;
    bool was_open = s->file != NULL;
    fmp_share_close_file(s);
    if(s->rx) {
        if(was_open && s->rx->path[0]) storage_common_remove(app->storage, s->rx->path);
        s->rx->path[0] = 0;
    }
}

static void fmp_share_stop(FmpShare* s, uint8_t phase, const char* error) {
    fmp_share_close_file(s);
    s->phase = phase;
    s->frame_ready = 0;
    s->tx_busy = 0;
    if(s->rx) s->rx->path[0] = 0;
    fmp_strlcpy(s->error, error ? error : "", sizeof(s->error));
}

/* Fails the transfer: drops the partial file, tells the phone with `type`
 * (DONE or CANCEL) and ends in the Error phase. */
static void fmp_share_fail(
    FmpApp* app,
    uint8_t type,
    const uint8_t* payload,
    uint16_t len,
    const char* error) {
    FmpShare* s = &app->share;
    fmp_share_discard_file(app);
    fmp_strlcpy(s->error, error, sizeof(s->error));
    fmp_share_reply(s, type, payload, len, FmpShareError);
}

bool fmp_share_active(const FmpApp* app) {
    if(!app) return false;
    uint8_t p = app->share.phase;
    return p >= FmpShareWaitInfo && p <= FmpShareReply;
}

const char* fmp_share_current_name(const FmpApp* app) {
    const FmpShare* s = &app->share;
    if(!s->rx) return "";
    return s->rx->name;
}

/* Offers the pending reply to the transport. Returns true when it was taken
 * (frame_ready is cleared); otherwise the same frame is offered again next
 * tick. */
static bool fmp_share_flush(FmpShare* s) {
    if(!s->tx) return false;
    if(!s->tx(s->tx_ctx, s->tx_frame, s->tx_len)) return false;
    s->frame_ready = 0;
    return true;
}

/* Replaces characters FAT or the app reject, drops leading blanks and
 * trailing blanks/dots, and caps the length. */
static void fmp_share_clean_name(char* name) {
    size_t len = strlen(name);
    if(len > FMP_SHARE_NAME_MAX) len = FMP_SHARE_NAME_MAX;
    for(size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if(c < 32 || c == 127 || strchr("/\\:*?\"<>|", (int)c)) name[i] = '_';
    }
    size_t start = 0;
    while(start < len && name[start] == ' ')
        start++;
    if(start) {
        memmove(name, name + start, len - start);
        len -= start;
    }
    while(len > 0 && (name[len - 1] == ' ' || name[len - 1] == '.'))
        len--;
    name[len] = 0;
}

/* ------------------------------------------------------------------------- */
/* Receive path: ring buffer (any thread) + parser + mailboxes               */
/* ------------------------------------------------------------------------- */

void fmp_share_rx_enqueue(FmpApp* app, const uint8_t* data, size_t len) {
    if(!app || !data) return;
    FmpShare* s = &app->share;
    if(!s->ring) return;
    for(size_t i = 0; i < len; i++) {
        uint8_t next = (uint8_t)((s->ring_head + 1) % FMP_SHARE_RX_RING);
        if(next == s->ring_tail) break; /* ring full: drop, the phone's CRC/ACK check fails */
        s->ring[s->ring_head] = data[i];
        s->ring_head = next;
    }
}

/* Called from fmp_share_tick() (through the ring) or directly by tests, always
 * on the thread that runs the app. DATA bytes are written straight to the open
 * file; tick() sends the ACK and handles all phase changes. */
static void fmp_share_parse(FmpShare* s) {
    while(s->rx_len >= 2) {
        if(s->rx_buf[0] != 'F' || s->rx_buf[1] != 'M') {
            memmove(s->rx_buf, s->rx_buf + 1, --s->rx_len);
            continue;
        }
        if(s->rx_len < FMP_SHARE_HDR) return;
        uint16_t plen = fmp_share_get_u16(&s->rx_buf[3]);
        if(plen > FMP_SHARE_PHONE_PAYLOAD_MAX) {
            /* Too long for any phone frame: slide one byte and resynchronise. */
            memmove(s->rx_buf, s->rx_buf + 1, --s->rx_len);
            continue;
        }
        uint16_t total = (uint16_t)(7 + plen);
        if(s->rx_len < total) return;
        uint16_t crc = fmp_share_get_u16(&s->rx_buf[5 + plen]);
        if(crc != fmp_share_crc16(&s->rx_buf[2], (size_t)3 + plen)) {
            memmove(s->rx_buf, s->rx_buf + 1, --s->rx_len);
            continue;
        }
        uint8_t type = s->rx_buf[2];
        const uint8_t* p = &s->rx_buf[FMP_SHARE_HDR];
        if(type == FMP_SHARE_TYPE_CANCEL && plen == 0) {
            s->cancel_rx = 1;
        } else if(type == FMP_SHARE_TYPE_INFO) {
            if(s->phase == FmpShareWaitInfo && s->rx && plen >= 10) {
                size_t nl = (size_t)plen - 10;
                if(nl > FMP_SHARE_NAME_MAX) nl = FMP_SHARE_NAME_MAX; /* clean_name() trims */
                s->info_index = p[0];
                s->info_count = p[1];
                s->info_size = fmp_share_get_u64(&p[2]);
                memcpy(s->rx->name, p + 10, nl);
                s->rx->name[nl] = 0;
                s->info_rx = 1;
            }
        } else if(type == FMP_SHARE_TYPE_DATA) {
            if(s->phase == FmpShareData) {
                size_t n = plen > 8 ? (size_t)plen - 8 : 0;
                uint64_t off = plen >= 8 ? fmp_share_get_u64(p) : 0;
                if(n == 0 || n > FMP_SHARE_CHUNK || s->end_rx || s->data_bad ||
                   off != s->received || !s->file || off + n > s->file_size) {
                    s->data_bad = 1;
                } else if(storage_file_write(s->file, p + 8, n) != n) {
                    s->write_err = 1;
                } else {
                    s->hash = fmp_hash_update(s->hash, p + 8, n);
                    s->received += n;
                    s->ack_rx = 1;
                }
            }
        } else if(type == FMP_SHARE_TYPE_END) {
            if(s->phase == FmpShareData && plen == 17 && !s->end_rx) {
                s->end_sent = fmp_share_get_u64(p);
                s->end_hash = fmp_share_get_u64(p + 8);
                s->end_status = p[16];
                s->end_rx = 1;
            }
        }
        s->rx_len = (uint8_t)(s->rx_len - total);
        if(s->rx_len) memmove(s->rx_buf, s->rx_buf + total, s->rx_len);
    }
}

void fmp_share_rx(FmpApp* app, const uint8_t* data, size_t len) {
    if(!app || (!data && len)) return;
    FmpShare* s = &app->share;
    if(!s->rx_buf) return;
    for(size_t i = 0; i < len; i++) {
        if(s->rx_len >= FMP_SHARE_PHONE_FRAME_MAX) {
            memmove(s->rx_buf, s->rx_buf + 1, --s->rx_len);
        }
        s->rx_buf[s->rx_len++] = data[i];
        fmp_share_parse(s);
    }
}

void fmp_share_rx_drain(FmpApp* app) {
    if(!app) return;
    FmpShare* s = &app->share;
    if(!s->ring || !s->rx_buf) return;
    while(s->ring_tail != s->ring_head) {
        uint8_t b = s->ring[s->ring_tail];
        s->ring_tail = (uint8_t)((s->ring_tail + 1) % FMP_SHARE_RX_RING);
        fmp_share_rx(app, &b, 1);
    }
}

/* ------------------------------------------------------------------------- */
/* Receive state machine                                                     */
/* ------------------------------------------------------------------------- */

/* INFO arrived: validate the name, pick a free destination, check space and
 * create the file; ACCEPT carries the verdict. */
static void fmp_share_offer(FmpApp* app) {
    FmpShare* s = &app->share;
    FmpShareRx* rx = s->rx;
    if(!rx) return;
    uint8_t p[1] = {FMP_SHARE_ACCEPT_OK};
    const char* error = NULL;

    s->file_index = s->info_index;
    s->file_count = s->info_count;
    s->file_size = s->info_size;
    s->received = 0;
    s->hash = FMP_SHARE_HASH_BASIS;
    rx->path[0] = 0;

    fmp_share_clean_name(rx->name);
    if(!rx->dir[0] || !fmp_name_valid(rx->name) || strlen(rx->name) > FMP_SHARE_NAME_MAX) {
        p[0] = FMP_SHARE_ACCEPT_BAD_NAME;
        error = "Bad file name";
    } else if(!fmp_unique_dir_entry(app, rx->dir, rx->name, rx->path, sizeof(rx->path))) {
        p[0] = FMP_SHARE_ACCEPT_BAD_NAME;
        error = "Bad file name";
    } else if(!fmp_dir_accepts_new_entries(rx->dir)) {
        p[0] = FMP_SHARE_ACCEPT_NO_CREATE;
        error = "Cannot create file";
    } else {
        uint64_t total = 0;
        uint64_t free_space = 0;
        if(storage_common_fs_info(app->storage, rx->dir, &total, &free_space) == FSE_OK &&
           s->info_size > free_space) {
            p[0] = FMP_SHARE_ACCEPT_NO_SPACE;
            error = "Not enough space";
        } else {
            File* f = storage_file_alloc(app->storage);
            if(!f) {
                p[0] = FMP_SHARE_ACCEPT_NO_MEM;
                error = "Out of memory";
            } else if(!storage_file_open(f, rx->path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
                storage_file_free(f);
                p[0] = FMP_SHARE_ACCEPT_NO_CREATE;
                error = "Cannot create file";
            } else {
                s->file = f;
                fmp_strlcpy(rx->name, fmp_basename(rx->path), sizeof(rx->name));
            }
        }
    }

    if(error) {
        rx->path[0] = 0;
        fmp_strlcpy(s->error, error, sizeof(s->error));
        fmp_share_reply(s, FMP_SHARE_TYPE_ACCEPT, p, 1, FmpShareError);
    } else {
        fmp_share_reply(s, FMP_SHARE_TYPE_ACCEPT, p, 1, FmpShareData);
    }
}

/* END arrived: compare size and FNV-1a hash, keep or remove the file and send
 * the DONE verdict. A good verdict for a file that is not the last one waits
 * for the next INFO. */
static void fmp_share_finish(FmpApp* app) {
    FmpShare* s = &app->share;
    FmpShareRx* rx = s->rx;
    bool ok = s->end_status == 0 && s->end_sent == s->file_size && s->end_sent == s->received &&
              s->end_hash == s->hash;
    uint8_t p[2] = {s->file_index, (uint8_t)(ok ? FMP_SHARE_DONE_OK : FMP_SHARE_DONE_VERIFY)};
    if(!ok) {
        fmp_share_discard_file(app);
        fmp_strlcpy(s->error, "File did not verify", sizeof(s->error));
        fmp_share_reply(s, FMP_SHARE_TYPE_DONE, p, 2, FmpShareError);
        return;
    }
    /* Close the finished file and keep it. */
    fmp_share_close_file(s);
    if(rx) rx->path[0] = 0;
    if(s->saved_count < 255) s->saved_count++;
    s->ack_rx = 0;
    s->data_bad = 0;
    s->write_err = 0;
    bool last = s->file_count == 0 || (uint16_t)s->file_index + 1 >= (uint16_t)s->file_count;
    fmp_share_reply(s, FMP_SHARE_TYPE_DONE, p, 2, last ? FmpShareDone : FmpShareWaitInfo);
}

/* ------------------------------------------------------------------------- */
/* Public control                                                            */
/* ------------------------------------------------------------------------- */

bool fmp_share_begin_receive(FmpApp* app, const char* dir, FmpScreen return_screen) {
    if(!app || !dir || !dir[0]) return false;
    FmpShare* s = &app->share;
    fmp_share_close_file(s);
    memset(s->error, 0, sizeof(s->error));
    s->phase = FmpShareIdle;
    s->reply_next = FmpShareIdle;
    s->frame_ready = 0;
    s->tx_busy = 0;
    s->tx_len = 0;
    s->info_rx = 0;
    s->end_rx = 0;
    s->ack_rx = 0;
    s->data_bad = 0;
    s->write_err = 0;
    s->cancel_rx = 0;
    s->link_lost = 0;
    s->ring_head = 0;
    s->ring_tail = 0;
    s->rx_len = 0;
    s->file_index = 0;
    s->file_count = 0;
    s->saved_count = 0;
    s->file_size = 0;
    s->received = 0;
    s->hash = FMP_SHARE_HASH_BASIS;
    s->info_index = 0;
    s->info_count = 0;
    s->info_size = 0;
    s->end_sent = 0;
    s->end_hash = 0;
    s->end_status = 0;
    if(strlen(dir) >= FMP_PATH_MAX) return false;
    if(!fmp_share_buffers_ensure(s)) return false;
    s->rx->dir[0] = 0;
    s->rx->path[0] = 0;
    s->rx->name[0] = 0;
    fmp_strlcpy(s->rx->dir, dir, sizeof(s->rx->dir));
    s->phase = FmpShareWaitInfo;
    app->share_return = return_screen;
    return true;
}

void fmp_share_cancel(FmpApp* app) {
    if(!app) return;
    FmpShare* s = &app->share;
    if(!fmp_share_active(app)) return;
    fmp_share_discard_file(app);
    fmp_strlcpy(s->error, "Cancelled", sizeof(s->error));
    fmp_share_reply(s, FMP_SHARE_TYPE_CANCEL, NULL, 0, FmpShareCancelled);
}

void fmp_share_free(FmpApp* app) {
    if(!app) return;
    FmpShare* s = &app->share;
    fmp_share_close_file(s);
    free(s->tx_frame);
    free(s->ring);
    free(s->rx_buf);
    free(s->rx);
    s->tx_frame = NULL;
    s->ring = NULL;
    s->rx_buf = NULL;
    s->rx = NULL;
    s->phase = FmpShareIdle;
    s->frame_ready = 0;
    s->tx_busy = 0;
    s->rx_len = 0;
    s->ring_head = 0;
    s->ring_tail = 0;
    s->tx = NULL;
    s->tx_ctx = NULL;
    s->link_bt = NULL;
    s->link_profile = NULL;
}

void fmp_share_tick(FmpApp* app) {
    if(!app) return;
    FmpShare* s = &app->share;
    fmp_share_rx_drain(app);
    if(!fmp_share_active(app)) return;

    if(s->cancel_rx) {
        s->cancel_rx = 0;
        fmp_share_discard_file(app);
        fmp_share_stop(s, FmpShareCancelled, "Cancelled from phone");
        return;
    }
    if(s->link_lost) {
        s->link_lost = 0;
        fmp_share_discard_file(app);
        fmp_share_stop(s, FmpShareError, "Bluetooth link lost");
        return;
    }
    if(s->tx_busy) return; /* a reply is still on its way out */

    switch(s->phase) {
    case FmpShareWaitInfo:
        if(!s->info_rx) return;
        s->info_rx = 0;
        fmp_share_offer(app);
        return;

    case FmpShareReply:
        if(!s->frame_ready) {
            s->phase = s->reply_next;
            return;
        }
        /* Without a transport the frame stays queued and is offered again. */
        if(!s->tx || !fmp_share_flush(s)) return;
        s->phase = s->reply_next;
        return;

    case FmpShareData:
        if(s->write_err) {
            s->write_err = 0;
            fmp_share_fail(app, FMP_SHARE_TYPE_CANCEL, NULL, 0, "Cannot write file");
            return;
        }
        if(s->data_bad) {
            s->data_bad = 0;
            fmp_share_fail(app, FMP_SHARE_TYPE_CANCEL, NULL, 0, "Transfer out of sync");
            return;
        }
        if(s->ack_rx) {
            uint8_t p[8];
            s->ack_rx = 0;
            fmp_share_put_u64(p, s->received);
            fmp_share_reply(s, FMP_SHARE_TYPE_ACK, p, 8, FmpShareData);
            return;
        }
        if(s->end_rx) {
            s->end_rx = 0;
            fmp_share_finish(app);
        }
        return;

    default:
        return;
    }
}
