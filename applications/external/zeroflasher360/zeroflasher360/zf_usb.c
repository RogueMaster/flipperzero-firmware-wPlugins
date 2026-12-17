/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_host.h"
#include "zf_protocol.h"
#include "../app/nand_optional_alloc.h"
#include <cli/cli_vcp.h>
#include <core/memmgr.h>
#include <furi_hal.h>
#include <furi_hal_usb_cdc.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include <input/input.h>

_Static_assert(
    ATOMIC_BOOL_LOCK_FREE == 2 && ATOMIC_INT_LOCK_FREE == 2 && ATOMIC_LONG_LOCK_FREE == 2,
    "USB IRQ state requires lock-free atomics");

enum {
    UsbRx = 1,
    UsbTx = 2,
    UsbState = 4,
    UsbJob = 8
};
enum {
    JobWork = 1,
    JobStop = 2,
    JobStream = 4,
    JobSpace = 8,
    ReplyIntervalMs = 3000,
    ReplyBudgetMs = 12000,
    ReplyTxMs = 750
};
typedef struct {
    atomic_bool ready[2];
    uint8_t packet[CDC_DATA_SZ]; /* Main-thread tail; retained while CDC owns it. */
    _Alignas(4) uint8_t frames[]; /* Two slots, each big enough for a framed batch. */
} ZfUsbStream;
typedef struct {
    ZfHost* host;
    FuriThreadId thread;
    atomic_bool connected, tx_ready, tx_stop, line_changed;
    _Atomic uint32_t epoch;
    _Atomic CdcCtrlLine lines;
    const uint8_t* tx_next;
    size_t tx_left;
    uint32_t tx_epoch;
    bool tx_failed;
    bool reading_header;
    bool idle_header;
    bool write_request;
    uint32_t active_epoch;
    uint32_t last_cmd, next, count, limit;
    uint8_t packet[CDC_DATA_SZ];
    size_t used;
    size_t size;
    FuriMessageQueue* keys;
    FuriThread* worker;
    ZfUsbStream* stream;
    unsigned batch;
    bool image;
    ZfCapture* capture;
    bool job_paced;
    atomic_bool job_active, job_abort, job_done;
    unsigned job_command;
    uint32_t job_argument, job_status, job_finished;
    uint8_t* job_data;
    uint8_t job_reply[4];
    bool terminal;
    const char* failure;
} ZfUsb;

static ZfTransfer report_transfer;
static void* report_context;
static ZfImageTiming image_timing;
static uint32_t verified_writes;
static char undo_path[64];

uint32_t zf_usb_verified_writes(void) {
    return verified_writes;
}

const char* zf_usb_undo_path(void) {
    return undo_path;
}

ZfImageTiming zf_usb_image_timing(void) {
    return image_timing;
}

void zf_usb_observe(ZfTransfer report, void* context) {
    report_transfer = report;
    report_context = context;
}

static void usb_page(ZfUsb* usb, unsigned cmd, uint32_t page) {
    if(!usb->capture && (cmd == 3 || cmd == 0x57)) ++verified_writes;
    if(!report_transfer || (cmd != 2 && cmd != 3 && cmd != 0x55 && cmd != 0x57)) return;
    bool writing = cmd == 3 || cmd == 0x57;
    if(!usb->count || usb->last_cmd != cmd || usb->next != page) {
        usb->count = 0;
        report_transfer(
            report_context, writing ? "USB write" : "USB read", 0, usb->limit, cmd < 4 ? 528 : 512);
    }
    usb->last_cmd = cmd;
    usb->next = page + 1;
    ++usb->count;
    if(!(usb->count % 16) || usb->count == usb->limit || usb->count == 1)
        report_transfer(
            report_context,
            writing ? "USB write" : "USB read",
            usb->count,
            usb->limit,
            cmd < 4 ? 528 : 512);
}

static void usb_rx(void* context) {
    ZfUsb* usb = context;
    furi_thread_flags_set(usb->thread, UsbRx);
}
static void usb_tx(void* context) {
    ZfUsb* usb = context;
    if(atomic_load_explicit(&usb->tx_ready, memory_order_acquire)) return;
    /* Only flag values are needed here; tx_ready publishes the owned source. */
    if(usb->tx_left && !atomic_load_explicit(&usb->tx_stop, memory_order_relaxed) &&
       atomic_load_explicit(&usb->connected, memory_order_relaxed) &&
       usb->tx_epoch == atomic_load_explicit(&usb->epoch, memory_order_relaxed) &&
       !atomic_load_explicit(&usb->job_abort, memory_order_relaxed)) {
        size_t size = MIN(usb->tx_left, (size_t)CDC_DATA_SZ);
        const uint8_t* next = usb->tx_next;
        usb->tx_next += size;
        usb->tx_left -= size;
        /* IRQ: one bounded PMA copy; no host, storage, waits or allocation. */
        furi_hal_cdc_send(0, (uint8_t*)next, size);
        return;
    }
    usb->tx_failed = usb->tx_left != 0;
    atomic_store_explicit(&usb->tx_ready, true, memory_order_release);
    furi_thread_flags_set(usb->thread, UsbTx);
}
static void usb_state(void* context, CdcState state) {
    ZfUsb* usb = context;
    usb->connected = state != 0;
    if(!usb->connected) {
        atomic_store(&usb->tx_stop, true);
        ++usb->epoch;
        if(atomic_load(&usb->job_active)) atomic_store(&usb->job_abort, true);
    }
    furi_thread_flags_set(usb->thread, UsbState);
}
static void usb_control(void* context, CdcCtrlLine lines) {
    ZfUsb* usb = context;
    if((usb->lines ^ lines) & CdcCtrlLineDTR) {
        atomic_store(&usb->tx_stop, true);
        ++usb->epoch;
        if(atomic_load(&usb->job_active)) atomic_store(&usb->job_abort, true);
    }
    usb->lines = lines;
    furi_thread_flags_set(usb->thread, UsbState);
}
static void usb_line(void* context, struct usb_cdc_line_coding* line) {
    UNUSED(line);
    ZfUsb* usb = context;
    usb->line_changed = true;
}
static CdcCallbacks usb_callbacks = {
    .tx_ep_callback = usb_tx,
    .rx_ep_callback = usb_rx,
    .state_callback = usb_state,
    .config_callback = usb_line,
    .ctrl_line_callback = usb_control,
};

static void usb_job_poll(ZfUsb* usb);
static bool usb_alive(ZfUsb* usb, uint32_t start) {
    bool active = atomic_load(&usb->job_active);
    if(active && !usb->job_paced) {
        usb_job_poll(usb);
        if(atomic_load(&usb->job_abort)) return false;
    }
    return usb->connected && usb->active_epoch == usb->epoch &&
           (active || !zf_host_cancelled(usb->host)) &&
           (uint32_t)(furi_get_tick() - start) <
               furi_ms_to_ticks(active && usb->job_paced ? ReplyTxMs : 30000);
}

static bool usb_read(void* context, void* data, size_t size) {
    ZfUsb* usb = context;
    uint8_t* dest = data;
    bool header = usb->reading_header;
    /* Allow the PC to pause between commands. After the header arrives, use
     * a shorter timeout so an incomplete payload cannot stall the session. */
    uint32_t timeout = usb->reading_header ? 30000 : 500;
    usb->reading_header = false;
    uint32_t start = furi_get_tick();
    while(size) {
        if(!usb_alive(usb, start) ||
           (uint32_t)(furi_get_tick() - start) >= furi_ms_to_ticks(timeout)) {
            usb->idle_header = header && dest == data;
            return false;
        }
        /* A short destination needs the spill buffer to retain the next command's bytes. */
        bool direct = usb->used == usb->size && size >= sizeof(usb->packet);
        if(usb->used == usb->size) {
            /* Leave OUT packets in USB hardware until needed: NAK provides backpressure. */
            int32_t received =
                furi_hal_cdc_receive(0, direct ? dest : usb->packet, sizeof(usb->packet));
            if(received <= 0) {
                furi_thread_flags_wait(UsbRx | UsbState, FuriFlagWaitAny, furi_ms_to_ticks(10));
                continue;
            }
            usb->size = (size_t)received;
            usb->used = 0;
        }
        size_t take = MIN(size, usb->size - usb->used);
        if(!direct) memcpy(dest, usb->packet + usb->used, take);
        if(header && dest == data) {
            unsigned op = *dest;
            usb->write_request = op == 3 || op == 5 || op == 6 || op == 0x57 || op == 0x58;
        }
        dest += take;
        size -= take;
        usb->used += take;
        start = furi_get_tick();
    }
    return true;
}

/* One bounded CDC send per IRQ. Both sources stay owned through completion. */
static bool usb_submit(ZfUsb* usb, const uint8_t* head, const uint8_t* data, size_t size) {
    if(size > (usb->image ? usb->batch * ZfImageFrameMax : 8u * CDC_DATA_SZ)) return false;
    uint32_t start = furi_get_tick();
    while(!usb->tx_ready) {
        if(!usb_alive(usb, start)) {
            atomic_store(&usb->tx_stop, true);
            return false;
        }
        furi_thread_flags_wait(UsbTx | UsbState, FuriFlagWaitAny, furi_ms_to_ticks(10));
    }
    if(!usb_alive(usb, start)) return false;
    size_t first = head ? CDC_DATA_SZ : MIN(size, (size_t)CDC_DATA_SZ);
    usb->tx_next = head ? data : data + first;
    usb->tx_left = head ? size : size - first;
    usb->tx_epoch = usb->active_epoch;
    usb->tx_failed = false;
    atomic_store(&usb->tx_stop, false);
    furi_thread_flags_clear(UsbTx);
    atomic_store_explicit(&usb->tx_ready, false, memory_order_release);
    furi_hal_cdc_send(0, (uint8_t*)(head ? head : data), first);
    return true;
}

static bool usb_packet(ZfUsb* usb, const uint8_t* data, size_t size) {
    return usb_submit(usb, NULL, data, size);
}

static bool usb_wait_tx(ZfUsb* usb) {
    uint32_t start = furi_get_tick();
    while(!usb->tx_ready) {
        if(!usb_alive(usb, start)) {
            atomic_store(&usb->tx_stop, true);
            return false;
        }
        furi_thread_flags_wait(UsbTx | UsbState, FuriFlagWaitAny, furi_ms_to_ticks(10));
    }
    return !usb->tx_failed;
}

static void* usb_pool_alloc(size_t size) {
    /* Called under the scheduler lock. The SDK allowance can span multiple
       heap blocks, while a contiguous 2 KiB remains for driver allocations. */
    return memmgr_get_free_heap() >= size + 8192u + 32u ? calloc(1, size) : NULL;
}

static bool usb_reserve_pool(ZfUsb* usb) {
    for(unsigned pages = usb->image ? ZfImageBatchMax : 1; pages; pages /= 2) {
        size_t bytes = sizeof(*usb->stream) + 2 * pages * ZfImageFrameMax;
        usb->stream = nand_optional_alloc_reserved(bytes, usb_pool_alloc, 2048u);
        if(usb->stream) {
            usb->batch = pages;
            for(unsigned slot = 0; slot < 2; ++slot)
                atomic_init(&usb->stream->ready[slot], false);
            return true;
        }
    }
    return false;
}

static bool usb_write(void* context, const void* data, size_t size) {
    ZfUsb* usb = context;
    const uint8_t* source = data;
    if(size > CDC_DATA_SZ) {
        /* Protocol replies are stack-resident; retain a copy across IRQs and teardown. */
        if(size > ZfImageFrameMax || !usb_wait_tx(usb)) goto failed;
        memcpy(usb->stream->frames, source, size);
        source = usb->stream->frames;
        if(!usb_submit(usb, source, source + CDC_DATA_SZ, size - CDC_DATA_SZ)) goto failed;
    } else if(!usb_packet(usb, source, size)) {
        goto failed;
    }
    /* Terminate full-sized replies; no short packet may split a 512-byte reply. */
    if(size && size % CDC_DATA_SZ == 0 && !usb_packet(usb, source + size, 0)) goto failed;
    /* The last completion may arrive alongside a DTR drop or reconnect.
       A drained packet alone cannot prove delivery to this host session. */
    if(!usb_wait_tx(usb) || !usb->connected || usb->active_epoch != usb->epoch) goto failed;
    return true;
failed:
    atomic_store(&usb->tx_stop, true);
    usb->terminal = true; /* An interrupted reply has no safe command boundary. */
    if(!usb->failure) usb->failure = "USB reply stopped. Restart the programmer.";
    return false;
}

/* Only the worker touches ZfHost during a job. The original thread owns
   decoding and TX runs; the IRQ only drains their already-owned packets.
   Acquire/release on job_done publishes the result and buffer. */
static bool usb_job_cancelled(void* context) {
    ZfUsb* usb = context;
    return atomic_load(&usb->job_abort);
}

static void usb_stream_produce(ZfUsb* usb) {
    ZfUsbStream* stream = usb->stream;
    furi_thread_flags_clear(JobSpace);
    unsigned begin = usb->job_command == 0x56 ? ZfReadEmmcBegin : ZfReadNandBegin;
    uint32_t status = atomic_load(&usb->job_abort) ?
                          ZfProtocolError :
                          zf_host_command(usb->host, begin, usb->job_argument, stream->frames + 4);
    for(uint32_t page = 0, slot = 0; page < usb->job_argument && !atomic_load(&usb->job_abort);
        page += usb->batch, slot ^= 1) {
        while(atomic_load_explicit(&stream->ready[slot], memory_order_acquire) &&
              !atomic_load(&usb->job_abort))
            furi_thread_flags_wait(JobSpace, FuriFlagWaitAny, furi_ms_to_ticks(50));
        if(atomic_load(&usb->job_abort)) break;
        size_t space = usb->batch * ZfImageFrameMax;
        uint8_t* frame = stream->frames + slot * space;
        if(!status) {
            unsigned pages = MIN(usb->batch, usb->job_argument - page);
            status = usb->image ? zf_host_image_frames(usb->host, frame, space, pages) :
                                  zf_host_command(usb->host, ZfReadNext, 0, frame + 4);
        }
        for(unsigned i = 0; i < 4; ++i)
            frame[i] = status >> (8 * i);
        /* Publish the status even on failure, before the producer exits. The
         * sender's acquire load must see the entire frame when it sees ready. */
        atomic_store_explicit(&stream->ready[slot], true, memory_order_release);
        furi_thread_flags_set(usb->thread, UsbJob);
        if(status) break;
    }
    /* Even an aborted job must finish CMD12/reset/deselect before quiescence. */
    usb->job_status = zf_host_command(usb->host, ZfReadEnd, 0, NULL);
}

ZF_IO_CODE static int32_t usb_worker(void* context) {
    ZfUsb* usb = context;
    for(;;) {
        uint32_t flags = furi_thread_flags_wait(
            JobWork | JobStop | JobStream, FuriFlagWaitAny, FuriWaitForever);
        if((flags & 0x80000000u) || (flags & JobStop)) break;
        if(flags & (JobWork | JobStream)) {
            (void)atomic_load_explicit(&usb->job_done, memory_order_acquire);
            if(flags & JobStream)
                usb_stream_produce(usb);
            else
                usb->job_status =
                    zf_host_command(usb->host, usb->job_command, usb->job_argument, usb->job_data);
            usb->job_finished = furi_get_tick();
            atomic_store_explicit(&usb->job_done, true, memory_order_release);
            furi_thread_flags_set(usb->thread, UsbJob);
        }
    }
    return 0;
}

static bool usb_reserve(ZfUsb* usb) {
    /* Momentum allocates the stack in alloc_ex and panics on exhaustion.
       Claim it first, then choose a pool using the remaining free blocks. */
    size_t stack = usb->image ? 4096u : 8192u;
    int32_t state = furi_kernel_lock();
    if(state < 0) return false;
    if(memmgr_heap_get_max_free_block() >= stack + 1024u &&
       memmgr_get_free_heap() >= stack + 1024u + 8192u + 2048u)
        usb->worker = furi_thread_alloc_ex("ZF flash", stack, usb_worker, usb);
    if(state == 0) (void)furi_kernel_unlock();
    if(!usb->worker) return false;
    if(usb_reserve_pool(usb)) return true;
    furi_thread_free(usb->worker);
    return false;
}

static void usb_job_poll(ZfUsb* usb) {
    InputKey key;
    while(furi_message_queue_get(usb->keys, &key, 0) == FuriStatusOk) {
        if(key == InputKeyBack) atomic_store(&usb->job_abort, true);
    }
    if(!usb->connected || usb->active_epoch != usb->epoch) atomic_store(&usb->job_abort, true);
}

static void usb_job_quiesce(ZfUsb* usb) {
    while(!atomic_load_explicit(&usb->job_done, memory_order_acquire)) {
        usb_job_poll(usb);
        furi_thread_flags_wait(UsbJob | UsbState, FuriFlagWaitAny, furi_ms_to_ticks(50));
    }
}

ZF_IO_CODE static bool usb_read_stream(void* context, unsigned command, uint32_t count) {
    ZfUsb* usb = context;
    if(!count) return true;
    for(unsigned slot = 0; slot < 2; ++slot)
        atomic_store(&usb->stream->ready[slot], false);
    furi_thread_flags_clear(UsbJob);
    usb->job_command = command;
    usb->job_argument = count;
    if(usb->image) image_timing = (ZfImageTiming){0};
    if(report_transfer)
        report_transfer(report_context, "USB read", 0, count, command == 0x56 ? 512 : 528);
    usb->job_status = 0;
    usb->job_paced = false;
    atomic_store(&usb->job_abort, false);
    atomic_store(&usb->job_active, true);
    atomic_store_explicit(&usb->job_done, false, memory_order_release);
    usb_job_poll(usb);
    uint32_t started = usb->image ? furi_get_tick() : 0, waiting = 0;
    furi_thread_flags_set(furi_thread_get_id(usb->worker), JobStream);
    bool ok = true;
    size_t pending = 0;
    for(uint32_t page = 0, slot = 0; page < count; page += usb->batch, slot ^= 1) {
        unsigned pages = MIN(usb->batch, count - page);
        uint32_t start = furi_get_tick();
        while(!atomic_load_explicit(&usb->stream->ready[slot], memory_order_acquire)) {
            usb_job_poll(usb);
            if(atomic_load(&usb->job_abort) || !usb_alive(usb, start) ||
               atomic_load_explicit(&usb->job_done, memory_order_acquire))
                break;
            furi_thread_flags_wait(UsbJob | UsbState, FuriFlagWaitAny, furi_ms_to_ticks(50));
        }
        if(atomic_load(&usb->job_abort) ||
           !atomic_load_explicit(&usb->stream->ready[slot], memory_order_acquire)) {
            ok = false;
            break;
        }
        /* Count only time the sender lacked an SD buffer. I/O overlapped
           with CDC transmission is deliberately excluded. */
        if(usb->image) waiting += furi_get_tick() - start;
        const uint8_t* frame = usb->stream->frames + slot * usb->batch * ZfImageFrameMax;
        uint32_t status = (uint32_t)frame[0] | (uint32_t)frame[1] << 8 | (uint32_t)frame[2] << 16 |
                          (uint32_t)frame[3] << 24;
        size_t remaining = status ? 4 : pages * (command == 0x56 ? 516 : 532);
        uint8_t* packet = usb->stream->packet;
        bool sent = true;
        if(pending) {
            size_t copied = CDC_DATA_SZ - pending;
            if(copied > remaining) copied = remaining;
            memcpy(packet + pending, frame, copied);
            pending += copied;
            frame += copied;
            remaining -= copied;
            if(pending == CDC_DATA_SZ) {
                size_t joined = remaining / CDC_DATA_SZ * CDC_DATA_SZ;
                sent = usb_submit(usb, packet, frame, joined) && usb_wait_tx(usb);
                frame += joined;
                remaining -= joined;
                pending = 0;
            }
        }
        size_t whole = remaining / CDC_DATA_SZ * CDC_DATA_SZ;
        if(sent && whole) {
            sent = usb_packet(usb, frame, whole);
            frame += whole;
            remaining -= whole;
        }
        if(sent) sent = usb_wait_tx(usb);
        if(sent) {
            /* Carry an SD tail across refills, even if the card is slower
               than USB. Live flash still flushes before waiting on hardware. */
            bool next_ready =
                !status && page + pages < count &&
                (usb->image ||
                 atomic_load_explicit(&usb->stream->ready[slot ^ 1], memory_order_acquire));
            if(next_ready || pending) {
                memcpy(packet + pending, frame, remaining);
                pending += remaining;
            }
            if(!next_ready) {
                /* Includes the final ZLP when the stream ends on a full packet. */
                sent = usb_packet(usb, pending ? packet : frame, pending ? pending : remaining) &&
                       usb_wait_tx(usb);
                pending = 0;
            }
        }
        if(!sent || status) {
            atomic_store(&usb->job_abort, true);
            ok = false;
            break;
        }
        if(usb->image && page + pages == count) {
            uint32_t elapsed = furi_get_tick() - started;
            image_timing.batch = usb->batch;
            image_timing.wait_percent = elapsed ? (uint64_t)waiting * 100 / elapsed : 0;
        }
        if(report_transfer && (!((page + pages) % 32) || page + pages == count))
            report_transfer(
                report_context, "USB read", page + pages, count, command == 0x56 ? 512 : 528);
        /* Release only after CDC completion; the worker cannot reuse in-flight data. */
        atomic_store_explicit(&usb->stream->ready[slot], false, memory_order_release);
        furi_thread_flags_set(furi_thread_get_id(usb->worker), JobSpace);
    }
    if(!ok) {
        atomic_store(&usb->job_abort, true);
        furi_thread_flags_set(furi_thread_get_id(usb->worker), JobSpace);
    }
    usb_job_quiesce(usb);
    if(usb->job_status || atomic_load(&usb->job_abort)) ok = false;
    atomic_store(&usb->job_active, false);
    if(!ok) {
        usb->terminal = true;
        usb->failure = usb->image ? zf_host_error(usb->host) : NULL;
        if(!usb->failure)
            usb->failure = !usb->connected || usb->active_epoch != usb->epoch ?
                               "USB disconnected.\nCheck cable and port.\nRestart the read." :
                               "Read stopped.\nRestart the read.";
    }
    return ok;
}

ZF_IO_CODE static bool
    usb_write_command(void* context, unsigned command, uint32_t argument, uint8_t data[528]) {
    ZfUsb* usb = context;
    unsigned prefix = 0;
    bool io_ok = true;
    uint32_t start = furi_get_tick();
    furi_thread_flags_clear(UsbJob);
    usb->job_command = command;
    usb->job_argument = argument;
    usb->job_data = data;
    usb->job_paced = true;
    memset(usb->job_reply, 0, sizeof(usb->job_reply));
    atomic_store(&usb->job_abort, false);
    atomic_store(&usb->job_active, true);
    atomic_store_explicit(&usb->job_done, false, memory_order_release);
    usb_job_poll(usb); /* Close the idle-to-active disconnect/Back window before work starts. */
    furi_thread_flags_set(furi_thread_get_id(usb->worker), JobWork);
    while(!atomic_load_explicit(&usb->job_done, memory_order_acquire)) {
        usb_job_poll(usb);
        uint32_t elapsed = (uint32_t)(furi_get_tick() - start);
        if(atomic_load(&usb->job_abort) || elapsed >= furi_ms_to_ticks(ReplyBudgetMs)) {
            usb->failure = elapsed >= furi_ms_to_ticks(ReplyBudgetMs) ?
                               "Write timed out.\nKeep undo files.\nCompare before retry." :
                               "Write interrupted.\nKeep undo files.\nCompare before retry.";
            atomic_store(&usb->job_abort, true);
            break;
        }
        if(prefix < 3 && elapsed >= furi_ms_to_ticks((prefix + 1) * ReplyIntervalMs)) {
            if(!usb_write(usb, usb->job_reply + prefix, 1)) {
                io_ok = false;
                usb->failure = "USB reply failed. Keep undo; compare before retry.";
                atomic_store(&usb->job_abort, true);
                break;
            }
            ++prefix;
        } else {
            furi_thread_flags_wait(UsbJob | UsbState, FuriFlagWaitAny, furi_ms_to_ticks(50));
        }
    }
    usb_job_poll(usb);
    bool done = atomic_load_explicit(&usb->job_done, memory_order_acquire);
    bool failed = !done || atomic_load(&usb->job_abort) ||
                  (done && (usb->job_status || (uint32_t)(usb->job_finished - start) >=
                                                   furi_ms_to_ticks(ReplyBudgetMs)));
    if(failed) {
        atomic_store(&usb->job_abort, true);
        usb->terminal = true;
        if(!usb->failure && done && usb->job_status) usb->failure = zf_host_error(usb->host);
        if(!usb->failure) usb->failure = "Write failed. Keep undo; compare before retry.";
    }
    /* Three zero low bytes are valid for both outcomes. Only this last byte
       distinguishes verified success from a generic failure (0x80000000). */
    usb->job_reply[3] = failed ? 0x80 : 0;
    bool sent = io_ok && usb->connected && usb->active_epoch == usb->epoch;
    if(sent) sent = usb_write(usb, usb->job_reply + prefix, sizeof(usb->job_reply) - prefix);
    if(!sent) {
        atomic_store(&usb->job_abort, true);
        usb->terminal = true;
        usb->failure = !usb->connected || usb->active_epoch != usb->epoch ?
                           "USB disconnected.\nKeep undo files.\nCompare before retry." :
                           "USB reply failed.\nKeep undo files.\nCompare before retry.";
    }
    /* On expiry an error is sent first, but no next request, SMC reset or
       buffer release is permitted until the in-flight command is quiescent. */
    usb_job_quiesce(usb);
    atomic_store(&usb->job_active, false);
    /* A failed USB acknowledgement cannot undo a completed read-back. */
    if(!failed) usb_page(usb, command, argument);
    return sent && !usb->terminal;
}

static uint32_t
    usb_command(void* context, unsigned command, uint32_t argument, uint8_t data[528]) {
    ZfUsb* usb = context;
    /* After capture starts the base is stale. Do not serve its pages or
     * permit a second host operation to interleave with this write. */
    if(usb->capture && usb->capture->next && !usb->write_request) {
        usb->failure = "Mixed USB commands.\nRestart capture.";
        usb->terminal = true;
        return ZfProtocolError;
    }
    if(usb->capture && usb->write_request) {
        ZfCapture* c = usb->capture;
        if(command == ZfCheckNandRange || command == ZfCheckEmmcRange ||
           !zf_capture_page(c, command, argument, data)) {
            usb->terminal = true;
            usb->failure = "Capture refused.\nCheck SD and range.\nUse full Write NAND.";
            return ZfProtocolError;
        }
        if(report_transfer && (c->next == 1 || !(c->next % 16) || c->next == c->pages))
            report_transfer(report_context, "Receiving to SD", c->next, c->pages, c->sector);
        return 0;
    }
    uint32_t status = zf_host_command(usb->host, command, argument, data);
    if(!status) {
        if(command == ZfCheckEmmcRange || command == ZfCheckNandRange) {
            usb->limit = argument;
            usb->count = 0;
        } else
            usb_page(usb, command, argument);
    }
    return status;
}

static void usb_drain(ZfUsb* usb) {
    usb->used = usb->size = 0;
    uint8_t discarded[CDC_DATA_SZ];
    uint32_t idle = furi_get_tick();
    while(usb->connected && !zf_host_cancelled(usb->host) &&
          (uint32_t)(furi_get_tick() - idle) < furi_ms_to_ticks(500)) {
        if(furi_hal_cdc_receive(0, discarded, sizeof(discarded))) idle = furi_get_tick();
        furi_delay_ms(5);
    }
}

typedef struct {
    File* file;
    uint32_t config, pages, sector;
    ZfCapture* capture;
} ZfUsbImage;

ZF_IO_CODE static const char* zf_usb_run_mode(
    Storage* storage,
    FuriMessageQueue* keys,
    bool writable,
    const ZfUsbImage* image) {
    verified_writes = 0;
    undo_path[0] = 0;
    image_timing = (ZfImageTiming){0};
    if(furi_hal_usb_get_config() != &usb_cdc_single || furi_hal_usb_is_locked())
        return "Close other USB modes before starting the programmer.";
    if(image && (writable || (!image->file && !image->capture))) return "SD is read only.";
    ZfUsb usb = {
        .host = zf_host_alloc(storage, keys, writable),
        .thread = furi_thread_get_current_id(),
        .tx_ready = true,
        .keys = keys,
        .batch = 1,
        .image = image != NULL,
        .capture = image ? image->capture : NULL};
    /* Select the only command source before exposing USB. Never fall back
     * to live flash if the file cannot be used. */
    if(image &&
       !zf_host_bind_image(usb.host, image->file, image->config, image->pages, image->sector)) {
        zf_host_free(usb.host);
        return "Cannot open SD dump.\nCheck file size.";
    }
    atomic_init(&usb.job_active, false);
    atomic_init(&usb.job_abort, false);
    atomic_init(&usb.job_done, true);
    /* Reuse the SDK's CDC driver, with PicoFlasher's host-discovery identity. */
    typedef struct {
        FuriHalUsbInterface interface;
        struct usb_device_descriptor descriptor;
    } UsbConfig;
    UsbConfig* config = malloc(sizeof(UsbConfig));
    config->descriptor = *usb_cdc_single.dev_descr;
    config->descriptor.idVendor = 0x600d;
    config->descriptor.idProduct = 0x7001;
    config->interface = usb_cdc_single;
    config->interface.dev_descr = &config->descriptor;
    if(!usb_reserve(&usb)) {
        free(config);
        zf_host_free(usb.host);
        return "Low RAM for USB.\nClose other apps\nor restart Flipper.";
    }
    CliVcp* cli = furi_record_open(RECORD_CLI_VCP);
    cli_vcp_disable(cli);
    const char* error = NULL;
    if(!furi_hal_usb_set_config(&config->interface, NULL)) {
        error = "USB mode setup failed.";
    } else {
        zf_host_set_cancel_check(usb.host, usb_job_cancelled, &usb);
        furi_thread_start(usb.worker);
        furi_hal_cdc_set_callbacks(0, &usb_callbacks, &usb);
        const ZfProtocolIo io = {
            &usb,
            usb_read,
            usb_write,
            usb_command,
            writable ? usb_write_command : NULL,
            usb_read_stream};
        while(!zf_host_cancelled(usb.host)) {
            if(usb.capture && usb.capture->next &&
               (!usb.connected || usb.active_epoch != usb.epoch)) {
                usb.failure = "Capture interrupted.\nNo BIN saved.";
                break;
            }
            if(!usb.connected) {
                usb.used = usb.size = 0;
                usb.tx_ready = true;
                furi_delay_ms(20);
                continue;
            }
            if(usb.active_epoch != usb.epoch) {
                usb.used = usb.size = 0;
                usb.tx_ready = true;
                usb.active_epoch = usb.epoch;
                usb.count = 0;
            }
            if(usb.line_changed) {
                usb.line_changed = false;
                /* Match the legacy SMC workaround at a command boundary. */
                uint8_t unused[528];
                zf_host_command(usb.host, 0x102, 0, unused);
            }
            usb.reading_header = true;
            usb.idle_header = false;
            usb.write_request = false;
            usb.limit = 0;
            bool ok = zf_protocol_step(&io);
            if(usb.terminal) break;
            if(usb.capture) {
                if(!ok && (usb.write_request || usb.capture->next)) {
                    usb.failure = "Capture interrupted.\nNo BIN saved.";
                    break;
                }
                if(ok && usb.capture->next == usb.capture->pages) break;
            }
            if(!ok) {
                if(writable && usb.write_request) {
                    usb.failure = "USB write stopped.\nKeep undo. Compare\nbefore retrying.";
                    break;
                }
                /* No bytes of an idle header belong to a bad frame. A new
                 * connection owns its queued requests, so never drain them. */
                if(usb.idle_header || usb.active_epoch != usb.epoch) continue;
                usb_drain(&usb);
                uint8_t unused[528];
                zf_host_command(usb.host, 0x22, 0, unused);
            }
        }
        atomic_store(&usb.tx_stop, true);
        furi_thread_flags_set(furi_thread_get_id(usb.worker), JobStop);
        furi_thread_join(usb.worker);
        zf_host_set_cancel_check(usb.host, NULL, NULL);
        if(usb.failure) error = usb.failure;
        furi_hal_cdc_set_callbacks(0, NULL, NULL);
        if(!furi_hal_usb_set_config(&usb_cdc_single, NULL))
            error = "USB mode could not be restored.";
    }
    furi_thread_free(usb.worker);
    cli_vcp_enable(cli);
    furi_record_close(RECORD_CLI_VCP);
    if(!error) error = zf_host_error(usb.host);
    snprintf(undo_path, sizeof(undo_path), "%s", zf_host_journal(usb.host));
    zf_host_free(usb.host);
    if(usb.stream && (furi_hal_usb_get_config() != &config->interface || usb.tx_ready))
        free(usb.stream);
    /* A pending transfer still owns the small SDK-only pool if restoration fails. */
    if(furi_hal_usb_get_config() != &config->interface) free(config);
    /* shortcut: retain this small SDK-only descriptor on failed teardown, until reboot;
       freeing it would leave USB pointing into unloaded FAP/stack memory. */
    furi_thread_flags_clear(UsbRx | UsbTx | UsbState | UsbJob);
    return error;
}

const char* zf_usb_run(Storage* storage, FuriMessageQueue* keys, bool writable) {
    return zf_usb_run_mode(storage, keys, writable, NULL);
}

const char* zf_usb_capture_run(
    Storage* storage,
    FuriMessageQueue* keys,
    File* source,
    uint32_t config,
    ZfCapture* capture) {
    if(!capture || !capture->output || capture->output == source || capture->next)
        return "Check capture file.";
    const ZfUsbImage image = {source, config, capture->pages, capture->sector, capture};
    return zf_usb_run_mode(storage, keys, false, &image);
}

const char* zf_usb_image_run(
    Storage* storage,
    FuriMessageQueue* keys,
    File* file,
    uint32_t config,
    uint32_t pages,
    uint32_t sector) {
    const ZfUsbImage image = {file, config, pages, sector, NULL};
    return zf_usb_run_mode(storage, keys, false, &image);
}
