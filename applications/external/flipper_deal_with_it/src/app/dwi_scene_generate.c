#include "include/app/dwi_scenes.h"

#include "include/app/dwi_sounds.h"
#include "include/domain/dwi_drop.h"
#include "include/domain/dwi_entropy.h"
#include "include/domain/dwi_text.h"
#include "include/persistence/dwi_corpus_store.h"
#include "include/platform/dwi_rng.h"
#include "include/platform/dwi_source.h"
#include "include/platform/dwi_storage.h"

#include <furi.h>
#include <string.h>

#define TICK_MS       50
#define PICK_ATTEMPTS 8

struct DwiSession {
    DwiStorage* corpus;
    DwiSourceHandle* source;
    FuriTimer* timer;
    DwiCorpusIndex index;
    DwiProgress progress;
    DwiPool pool;
    DwiRecent recent;
    DwiPhase phase;
    uint32_t frame;
    uint32_t seed;
    uint32_t drop_start_ms;
    uint32_t last_press_ms;
    uint8_t pieces_done;
    uint8_t picked;
    char text[DWI_TEXT_MAX];
    DwiLayout layout;
    uint8_t piece_start[DWI_PIECES];
};

static uint8_t glyph_width(void* ctx, uint8_t latin1_char) {
    UNUSED(ctx);
    UNUSED(latin1_char);
    return DWI_GLYPH_W;
}

static void on_sample(void* context, uint32_t sample) {
    DwiSession* s = context;
    dwi_pool_mix(&s->pool, sample);
    if(s->phase == DwiPhaseCollecting) {
        dwi_progress_event(&s->progress, furi_get_tick());
    }
}

static void session_free(DwiSession* s) {
    if(s->timer != NULL) {
        furi_timer_stop(s->timer);
        furi_timer_free(s->timer);
    }
    dwi_source_close(s->source);
    dwi_storage_close(s->corpus);
    free(s);
}

static void tick_cb(void* context) {
    view_dispatcher_send_custom_event(((DwiApp*)context)->view_dispatcher, DwiEventTick);
}

static void input_cb(void* context, DwiGenerateInput input) {
    view_dispatcher_send_custom_event(
        ((DwiApp*)context)->view_dispatcher,
        input == DwiGenerateInputOk ? DwiEventOk : DwiEventAgain);
}

/* The index is large, so the session lives on the heap. */
static DwiSession* session_alloc(DwiApp* app) {
    DwiStorage* corpus = dwi_storage_open_corpus(app->settings.lang);
    if(corpus == NULL) {
        app->error = DwiErrorNoCorpus;
        return NULL;
    }
    DwiSession* s = malloc(sizeof(*s));
    memset(s, 0, sizeof(*s));
    s->corpus = corpus;
    app->corpus_result = dwi_corpus_index(dwi_storage_read_line, corpus, &s->index);
    if(app->corpus_result.status != DwiCorpusOk) {
        app->error = DwiErrorCorpus;
        session_free(s);
        return NULL;
    }
    s->source = dwi_source_open(app->settings.source, on_sample, s);
    if(s->source == NULL) {
        app->error = DwiErrorRadio;
        session_free(s);
        return NULL;
    }
    s->timer = furi_timer_alloc(tick_cb, FuriTimerTypePeriodic, app);
    dwi_pool_init(&s->pool, dwi_rng_u32());
    dwi_recent_init(&s->recent);
    return s;
}

static void begin(const DwiApp* app, DwiSession* s) {
    uint32_t now = furi_get_tick();
    dwi_progress_start(&s->progress, app->settings.source, now);
    s->phase = DwiPhaseCollecting;
    s->frame = 0;
    s->seed = dwi_rng_u32();
    s->last_press_ms = now;
    s->pieces_done = 0;
    s->picked = 0;
    s->text[0] = '\0';
    s->layout.count = 0;
    memset(s->piece_start, UINT8_MAX, sizeof(s->piece_start));
}

static void push_frame(const DwiApp* app, const DwiSession* s) {
    DwiGenerateFrame f = {
        .phase = s->phase,
        .frame = s->frame,
        .seed = s->seed,
        .permille = s->progress.permille,
        .text = s->picked > 0 ? s->text : NULL,
        .layout = s->layout,
        .glasses_y = s->phase == DwiPhaseCollecting ?
                         DWI_DROP_FROM_Y :
                         dwi_drop_y(furi_get_tick() - s->drop_start_ms),
        .status = dwi_str(app, (DwiStr)(DwiStrMash + s->progress.source)),
        .hint = dwi_str(app, DwiStrAgain),
    };
    for(uint8_t k = 0; k < DWI_PIECES; k++) {
        f.piece_permille[k] = dwi_progress_piece(&s->progress, k);
        f.piece_start[k] = s->piece_start[k];
    }
    dwi_view_generate_set_frame(app->generate, &f);
}

/* Appends the next displayed chunk to the text. A chunk that does not fit the screen can only
 * come from a hand-edited corpus, so a few other draws of that chunk are tried; the chunks
 * already shown are never changed. Greedy wrapping keeps their positions when text is added. */
static DwiCorpusStatus pick_chunk(DwiSession* s, uint8_t k) {
    uint8_t column = s->index.order[k] - 1;
    size_t start = k == 0 ? 0 : dwi_latin1_len(s->text) + 1;
    char piece[DWI_PIECE_MAX + 1];
    for(uint8_t attempt = 0; attempt < PICK_ATTEMPTS; attempt++) {
        uint16_t i =
            dwi_pick_fresh(&s->pool, &s->recent, column, dwi_rng_u32, s->index.count[column]);
        if(!dwi_corpus_piece(
               &s->index, dwi_storage_line_at, s->corpus, column, i, piece, sizeof(piece))) {
            return DwiCorpusBadText;
        }
        if(k > 0) {
            s->text[start - 1] = ' ';
        }
        memcpy(s->text + start, piece, dwi_latin1_len(piece) + 1);
        if(k == 0) {
            s->text[0] = dwi_latin1_upper(s->text[0]);
        }
        if(dwi_layout_wrap(s->text, glyph_width, NULL, &s->layout)) {
            s->piece_start[k] = (uint8_t)start;
            s->picked++;
            return DwiCorpusOk;
        }
    }
    return DwiCorpusTooLong;
}

static void settle_pieces(const DwiApp* app, DwiSession* s, uint32_t now) {
    while(s->pieces_done < DWI_PIECES &&
          dwi_progress_piece(&s->progress, s->pieces_done) == DWI_PROGRESS_FULL) {
        s->pieces_done++;
        if(s->pieces_done < DWI_PIECES) {
            notification_message(app->notification, &dwi_sequence_piece);
        } else {
            s->phase = DwiPhaseDropping;
            s->drop_start_ms = now;
            notification_message(app->notification, &dwi_sequence_finish);
        }
    }
}

/* False when the corpus cannot supply a text; app->corpus_result then holds the reason. */
static bool advance(DwiApp* app, DwiSession* s) {
    uint32_t now = furi_get_tick();
    if(s->phase == DwiPhaseCollecting) {
        dwi_source_poll(s->source);
        /* A chunk is picked when its third of the bar begins, so every sample gathered so far
         * has shaped it. */
        while(s->picked < DWI_PIECES && dwi_progress_piece(&s->progress, s->picked) > 0) {
            DwiCorpusStatus status = pick_chunk(s, s->picked);
            if(status != DwiCorpusOk) {
                app->corpus_result = (DwiCorpusResult){.status = status, .line = 0};
                return false;
            }
        }
        settle_pieces(app, s, now);
    } else if(s->phase == DwiPhaseDropping && now - s->drop_start_ms >= DWI_DROP_MS) {
        s->phase = DwiPhaseDone;
    }
    s->frame++;
    return true;
}

static void software_press(DwiSession* s) {
    uint32_t now = furi_get_tick();
    on_sample(s, now - s->last_press_ms);
    s->last_press_ms = now;
}

void dwi_scene_generate_on_enter(void* context) {
    DwiApp* app = context;
    DwiSession* s = session_alloc(app);
    if(s == NULL) {
        scene_manager_next_scene(app->scene_manager, DwiSceneError);
        return;
    }
    app->session = s;
    begin(app, s);
    push_frame(app, s);
    dwi_view_generate_set_input_callback(app->generate, input_cb, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, DwiViewIdGenerate);
    furi_timer_start(s->timer, furi_ms_to_ticks(TICK_MS));
}

bool dwi_scene_generate_on_event(void* context, SceneManagerEvent event) {
    DwiApp* app = context;
    DwiSession* s = app->session;
    if(event.type != SceneManagerEventTypeCustom) {
        return false;
    }
    switch(event.event) {
    case DwiEventTick:
        if(advance(app, s)) {
            push_frame(app, s);
        } else {
            app->error = DwiErrorCorpus;
            scene_manager_next_scene(app->scene_manager, DwiSceneError);
        }
        return true;
    case DwiEventOk:
        if(app->settings.source == DwiSourceSoftware) {
            software_press(s);
        }
        return true;
    case DwiEventAgain:
        if(s->phase == DwiPhaseDone) {
            begin(app, s);
            push_frame(app, s);
        }
        return true;
    default:
        return false;
    }
}

void dwi_scene_generate_on_exit(void* context) {
    DwiApp* app = context;
    if(app->session != NULL) {
        session_free(app->session);
        app->session = NULL;
    }
}
