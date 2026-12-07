#include "vbe_writer.h"

#include "vbe_plan.h"

#include <nfc/nfc.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller_sync.h>
#include <nfc/protocols/mf_classic/mf_classic_poller_sync.h>
#include <stdio.h>
#include <string.h>

struct VbeWriter {
    FuriThread* thread;
    Nfc* nfc;
    volatile bool stop;
    bool started;

    MfClassicData* orig;
    MfClassicBlock pend[64];
    uint64_t mask;
    volatile uint64_t done_mask;
    uint64_t seen_mask;
    uint64_t uncertain_mask;
    MfClassicBlock seen[64];
    Iso14443_3aData* iso;

    VbeWriterCallback callback;
    void* callback_context;
};

typedef enum {
    StepOk,
    StepCardLost,
    StepWrongCard,
    StepFailed,
} StepResult;

static void emit(VbeWriter* w, VbeWriterEvent ev, const VbeWriteStatus* s) {
    w->callback(w->callback_context, ev, s);
}

static StepResult map_error(MfClassicError err, VbeWriteStatus* s, const char* what) {
    if(err == MfClassicErrorNone) return StepOk;
    // A card leaving the field often shows up as a protocol error or a partial read. Retrying is
    // safe: every block is read before it is written.
    if(err == MfClassicErrorNotPresent || err == MfClassicErrorTimeout ||
       err == MfClassicErrorProtocol || err == MfClassicErrorPartialRead) {
        return StepCardLost;
    }
    snprintf(
        s->text,
        sizeof(s->text),
        "%s: %s",
        what,
        err == MfClassicErrorAuth ? "authentication failed" : "card refused it");
    return StepFailed;
}

// The value block address bytes (12..15) match.
static bool same_address(const MfClassicBlock* a, const MfClassicBlock* b) {
    return memcmp(&a->data[12], &b->data[12], 4) == 0;
}

static bool same_block(const MfClassicBlock* a, const MfClassicBlock* b) {
    return memcmp(a->data, b->data, MF_CLASSIC_BLOCK_SIZE) == 0;
}

static void uid_to_text(const uint8_t* uid, size_t len, char* out, size_t out_size) {
    size_t n = 0;
    out[0] = '\0';
    for(size_t i = 0; i < len && n + 3 < out_size; i++) {
        n += snprintf(out + n, out_size - n, "%02X", uid[i]);
    }
}

static bool wait_for_card(VbeWriter* w, Iso14443_3aData* iso) {
    while(!w->stop) {
        if(iso14443_3a_poller_sync_read(w->nfc, iso) == Iso14443_3aErrorNone) return true;
        furi_delay_ms(150);
    }
    return false;
}

// On StepFailed `s->text` says why; the caller emits the event.
static StepResult
    write_one(VbeWriter* w, uint8_t blk, uint8_t index, uint8_t total, VbeWriteStatus* sp) {
    VbeWriteStatus s;
    memset(&s, 0, sizeof(s));
    s.index = index;
    s.total = total;

    // Never a trailer or the manufacturer block: the plan would say NO, this is the backstop.
    furi_check(!mf_classic_is_sector_trailer(blk));
    const MfClassicBlock* target = &w->pend[blk];
    const uint8_t sector = blk >> 2;

    int32_t old_v = 0, new_v = 0;
    uint8_t addr;
    const bool new_is_value = mf_classic_block_to_value(target, &new_v, &addr);

    // Label from what was read at the start (same text as the review screen).
    {
        const bool orig_is_value = mf_classic_block_to_value(&w->orig->block[blk], &old_v, &addr);
        const VbePlan p0 = vbe_plan_block(
            w->orig,
            blk,
            orig_is_value,
            old_v,
            new_is_value,
            new_v,
            same_address(&w->orig->block[blk], target));
        if(orig_is_value && new_is_value) {
            snprintf(
                s.label,
                sizeof(s.label),
                "S%dB%d %ld>%ld %s",
                sector,
                blk & 3,
                (long)old_v,
                (long)new_v,
                vbe_method_name(p0.method));
        } else {
            snprintf(
                s.label,
                sizeof(s.label),
                "S%dB%d bytes %s",
                sector,
                blk & 3,
                vbe_method_name(p0.method));
        }
    }
    emit(w, VbeWriterEventProgress, &s);

    char what[16];
    snprintf(what, sizeof(what), "S%dB%d", sector, blk & 3);

    // 0. Is it still the same card? Every _sync_ call activates whatever is in the field, so
    //    the UID is checked again before each block.
    {
        const Iso14443_3aError ie = iso14443_3a_poller_sync_read(w->nfc, w->iso);
        if(ie != Iso14443_3aErrorNone) return StepCardLost;
        size_t got_len = 0, exp_len = 0;
        const uint8_t* got = iso14443_3a_get_uid(w->iso, &got_len);
        const uint8_t* exp = mf_classic_get_uid(w->orig, &exp_len);
        if(got_len != exp_len || memcmp(got, exp, exp_len) != 0) {
            uid_to_text(got, got_len, sp->text, sizeof(sp->text));
            return StepWrongCard;
        }
    }

    // 1. What does the card hold now?
    MfClassicKeyType rk;
    if(!vbe_plan_read_key(w->orig, blk, &rk)) {
        snprintf(s.text, sizeof(s.text), "%s: no read access", what);
        memcpy(sp->text, s.text, sizeof(s.text));
        return StepFailed;
    }
    MfClassicKey read_key = mf_classic_get_key(w->orig, sector, rk);
    MfClassicBlock cur;
    StepResult r =
        map_error(mf_classic_poller_sync_read_block(w->nfc, blk, &read_key, rk, &cur), &s, what);
    if(r != StepOk) {
        memcpy(sp->text, s.text, sizeof(s.text));
        return r;
    }

    w->seen[blk] = cur;
    w->seen_mask |= 1ULL << blk;
    w->uncertain_mask &= ~(1ULL << blk);

    if(same_block(&cur, target)) return StepOk; // already there (earlier attempt)

    // 2. Pick the method from the current card value and write.
    int32_t cur_v = 0;
    const bool cur_is_value = mf_classic_block_to_value(&cur, &cur_v, &addr);
    const VbePlan plan = vbe_plan_block(
        w->orig, blk, cur_is_value, cur_v, new_is_value, new_v, same_address(&cur, target));
    if(plan.method == VbeMethodNo) {
        snprintf(s.text, sizeof(s.text), "%s: not allowed by access bits", what);
        memcpy(sp->text, s.text, sizeof(s.text));
        return StepFailed;
    }

    // Hard backstop, whatever the plan said: never block 0, never a block without a known key.
    furi_check(blk != 0 && blk < 64);
    furi_check(mf_classic_is_key_found(w->orig, sector, plan.key_type));
    MfClassicKey key = mf_classic_get_key(w->orig, sector, plan.key_type);
    MfClassicError err;
    // From here until a read comes back, the card may or may not hold the new value.
    w->uncertain_mask |= 1ULL << blk;
    if(plan.method == VbeMethodWr) {
        MfClassicBlock data = *target;
        err = mf_classic_poller_sync_write_block(w->nfc, blk, &key, plan.key_type, &data);
    } else {
        int32_t result = 0;
        err = mf_classic_poller_sync_change_value(
            w->nfc, blk, &key, plan.key_type, plan.diff, &result);
        if(err == MfClassicErrorNone && result != new_v) {
            // change_value read the block after the transfer: that is what the card holds now.
            mf_classic_value_to_block(result, addr, &w->seen[blk]);
            w->uncertain_mask &= ~(1ULL << blk);
            snprintf(s.text, sizeof(s.text), "%s: value is %ld", what, (long)result);
            memcpy(sp->text, s.text, sizeof(s.text));
            return StepFailed;
        }
    }
    r = map_error(err, &s, what);
    if(r != StepOk) {
        memcpy(sp->text, s.text, sizeof(s.text));
        return r;
    }

    // 3. Read back and compare.
    s.verifying = true;
    emit(w, VbeWriterEventProgress, &s);
    MfClassicBlock back;
    r = map_error(mf_classic_poller_sync_read_block(w->nfc, blk, &read_key, rk, &back), &s, what);
    if(r != StepOk) {
        memcpy(sp->text, s.text, sizeof(s.text));
        return r;
    }
    w->seen[blk] = back;
    w->uncertain_mask &= ~(1ULL << blk);
    if(!same_block(&back, target)) {
        snprintf(s.text, sizeof(s.text), "%s: read-back differs", what);
        memcpy(sp->text, s.text, sizeof(s.text));
        return StepFailed;
    }
    return StepOk;
}

static int32_t vbe_writer_thread(void* context) {
    VbeWriter* w = context;
    VbeWriteStatus s;
    memset(&s, 0, sizeof(s));

    Iso14443_3aData* iso = w->iso;

    do {
        if(!wait_for_card(w, iso)) break; // stopped

        size_t got_len = 0, exp_len = 0;
        const uint8_t* got = iso14443_3a_get_uid(iso, &got_len);
        const uint8_t* exp = mf_classic_get_uid(w->orig, &exp_len);
        if(got_len != exp_len || memcmp(got, exp, exp_len) != 0) {
            uid_to_text(got, got_len, s.text, sizeof(s.text));
            emit(w, VbeWriterEventWrongCard, &s);
            break;
        }
        emit(w, VbeWriterEventCardFound, &s);

        uint8_t total = 0;
        for(uint64_t m = w->mask; m; m &= m - 1)
            total++;
        s.total = total;

        uint8_t index = 0, done = 0;
        bool ok = true;
        for(uint8_t blk = 0; blk < 64 && ok && !w->stop; blk++) {
            if(!((w->mask >> blk) & 1)) continue;
            index++;
            s.text[0] = '\0';
            const StepResult r = write_one(w, blk, index, total, &s);
            if(r == StepOk) {
                done++;
                w->done_mask |= 1ULL << blk;
            } else {
                ok = false;
                s.index = done;
                if(r == StepCardLost)
                    emit(w, VbeWriterEventCardLost, &s);
                else if(r == StepWrongCard)
                    emit(w, VbeWriterEventWrongCard, &s);
                else
                    emit(w, VbeWriterEventFailed, &s);
            }
        }
        if(ok && !w->stop) {
            s.index = done;
            emit(w, VbeWriterEventDone, &s);
        }
    } while(false);

    return 0;
}

VbeWriter* vbe_writer_alloc(
    const MfClassicData* orig,
    const MfClassicBlock* pend,
    uint64_t pend_mask,
    VbeWriterCallback callback,
    void* context) {
    furi_assert(callback);
    VbeWriter* w = malloc(sizeof(VbeWriter));
    w->orig = mf_classic_alloc();
    mf_classic_copy(w->orig, orig);
    memcpy(w->pend, pend, sizeof(w->pend));
    w->mask = pend_mask;
    w->done_mask = 0;
    w->seen_mask = 0;
    w->uncertain_mask = 0;
    w->iso = iso14443_3a_alloc();
    w->callback = callback;
    w->callback_context = context;
    w->stop = false;
    w->started = false;
    w->nfc = nfc_alloc();
    w->thread = furi_thread_alloc_ex("VbeWriter", 4 * 1024, vbe_writer_thread, w);
    return w;
}

void vbe_writer_start(VbeWriter* w) {
    furi_assert(w);
    furi_assert(!w->started);
    w->started = true;
    furi_thread_start(w->thread);
}

void vbe_writer_stop(VbeWriter* w) {
    furi_assert(w);
    if(!w->started) return;
    w->stop = true;
    furi_thread_join(w->thread);
    w->started = false;
}

uint64_t vbe_writer_seen_mask(const VbeWriter* w) {
    furi_assert(w);
    return w->seen_mask;
}

const MfClassicBlock* vbe_writer_seen(const VbeWriter* w) {
    furi_assert(w);
    return w->seen;
}

uint64_t vbe_writer_uncertain_mask(const VbeWriter* w) {
    furi_assert(w);
    return w->uncertain_mask;
}

uint64_t vbe_writer_done_mask(const VbeWriter* w) {
    furi_assert(w);
    return w->done_mask;
}

void vbe_writer_free(VbeWriter* w) {
    furi_assert(w);
    vbe_writer_stop(w);
    furi_thread_free(w->thread);
    nfc_free(w->nfc);
    iso14443_3a_free(w->iso);
    mf_classic_free(w->orig);
    free(w);
}
