#include <furi.h>
#include <furi_hal_light.h>
#include <furi_hal_speaker.h>
#include <gui/gui.h>

#include "toccata_synth.h"

/* Bach, Toccata and Fugue in D minor, BWV 565.
 * The score keeps the written pitches. Playback moves a phrase by
 * octaves into C4-C7 and keeps the written intervals, so a step does
 * not jump an octave. A rest or a leap wider than a tenth may change
 * register. Stored chords sound together on the PCM organ synth.
 * A4 is 440. The status LED follows the top pitch.
 * Tempo is an absolute tick deadline. furi_delay_ms waits an extra tick,
 * so sleeping a step and then advancing the score by that step runs slow.
 * The number on screen is the opening Adagio quarter. 50 plays the
 * file as stored. */

enum {
    Rest = 0,
};

enum {
    PartToccata,
    PartFugue,
    PartCoda,
};

typedef struct {
    uint16_t ms;
    uint8_t n;
    uint8_t flags;
    uint8_t tone[4];
} Ev;

#include "toccata_score.inc"

#define SCORE_LEN  (sizeof(score) / sizeof(score[0]))
#define BPM_MIN    50
#define BPM_MAX    150
#define BPM_STEP   5
#define HEARD_SEEK 5000

/* Low 2 bits are the dynamic. Bit 2 is unused. Bits 3-4 are the part. */
static uint8_t ev_part(uint8_t flags) {
    return (flags >> 3) & 3;
}

static uint8_t ev_dyn(uint8_t flags) {
    return flags & 3;
}

typedef struct {
    Gui* gui;
    ViewPort* viewport;
    FuriMessageQueue* input;
    FuriMutex* mutex;
    FuriThread* thread;
    uint8_t volume_step;
    uint8_t bpm;
    uint8_t part;
    size_t note;
    uint32_t played_ms;
    int32_t seek_ms;
    bool paused;
    bool finished;
    bool stop;
    bool speaker_ok;
} ToccataApp;

/* Equal temperament, A4 = 440. Index 0 is C2, index 60 is C7. */
static const uint16_t hz_table[61] = {
    65,   69,   73,   78,   82,   87,   92,   98,   104,  110,  117,  123,  131,  139, 147, 156,
    165,  175,  185,  196,  208,  220,  233,  247,  262,  277,  294,  311,  330,  349, 370, 392,
    415,  440,  466,  494,  523,  554,  587,  622,  659,  698,  740,  784,  831,  880, 932, 988,
    1047, 1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976, 2093,
};

static const char* part_name(uint8_t part) {
    switch(part) {
    case PartToccata:
        return "Toccata";
    case PartFugue:
        return "Fugue";
    case PartCoda:
        return "Coda";
    default:
        return "";
    }
}

static uint32_t note_start(size_t index) {
    uint32_t t = 0;
    if(index > SCORE_LEN) index = SCORE_LEN;
    for(size_t n = 0; n < index; n++)
        t += score[n].ms;
    return t;
}

static size_t note_at(uint32_t ms, uint32_t* into) {
    uint32_t t = 0;
    for(size_t n = 0; n < SCORE_LEN; n++) {
        uint32_t len = score[n].ms;
        if(ms < t + len) {
            *into = ms - t;
            return n;
        }
        t += len;
    }
    *into = 0;
    return SCORE_LEN;
}

static uint32_t heard_of(uint32_t unscaled, uint8_t bpm) {
    if(bpm < BPM_MIN) bpm = BPM_MIN;
    return (unscaled * 50u) / bpm;
}

static uint16_t semi_hz(uint8_t semi) {
    if(semi > 60) semi = 60;
    return hz_table[semi];
}

/* C4 is index 24, C7 is index 60. Playback keeps written intervals
 * inside that band. A rest, or a leap wider than a tenth, may pick a
 * new octave so the next phrase sits near C5-B5. */
#define BAND_LO      24
#define BAND_HI      60
#define LEAP_RESTART 15
#define LOOK_NOTES   96

static uint8_t play_tone[SCORE_LEN];
static uint8_t look_notes[LOOK_NOTES];
static uint8_t look_seen[LOOK_NOTES];
static int look_folds;

static uint8_t ev_top(const Ev* ev) {
    return ev->tone[ev->n - 1];
}

static int fold_band(int semi) {
    while(semi < BAND_LO)
        semi += 12;
    while(semi > BAND_HI)
        semi -= 12;
    return semi;
}

static size_t look_window(size_t start) {
    size_t count = 0;
    uint32_t t = 0;
    int prev = -1;
    for(size_t i = start; i < SCORE_LEN && count < LOOK_NOTES; i++) {
        if(score[i].n == 0) break;
        int written = ev_top(&score[i]);
        if(prev >= 0) {
            int leap = written - prev;
            if(leap < 0) leap = -leap;
            if(leap > LEAP_RESTART) break;
        }
        look_notes[count++] = (uint8_t)written;
        prev = written;
        t += score[i].ms;
        if(t >= 8000 && count >= 24) break;
    }
    return count;
}

static int window_cost(int start_play, size_t count) {
    int folds = 0;
    int below = 0;
    int high = 0;
    int played = start_play;
    int prev = look_notes[0];
    look_seen[0] = (uint8_t)played;
    if(played < 36) below++;
    if(played > 50) high++;
    for(size_t n = 1; n < count; n++) {
        int desired = played + ((int)look_notes[n] - prev);
        int folded = fold_band(desired);
        if(folded != desired) folds++;
        if(folded < 36) below++;
        if(folded > 50) high++;
        played = folded;
        prev = look_notes[n];
        look_seen[n] = (uint8_t)played;
    }
    for(size_t a = 0; a < count; a++) {
        for(size_t b = a + 1; b < count; b++) {
            if(look_seen[b] < look_seen[a]) {
                uint8_t tmp = look_seen[a];
                look_seen[a] = look_seen[b];
                look_seen[b] = tmp;
            }
        }
    }
    int median = look_seen[count / 2];
    int dist = median - 43;
    if(dist < 0) dist = -dist;
    int cost = folds * 80 + below * 5 + high * 6 + dist * 2;
    if(start_play < 36) cost += 16;
    if(start_play > 48) cost += 12;
    if(median > 47) cost += (median - 47) * 8;
    look_folds = folds;
    return cost;
}

static int start_pitch(size_t index, int prev_written, int prev_play, int leap, bool have_prev) {
    size_t count = look_window(index);
    int first = look_notes[0];
    int best = fold_band(first);
    int best_cost = 100000;
    bool keep_down = false;
    bool keep_up = false;
    int prev_shift = have_prev ? (prev_play - prev_written) : 0;
    if(have_prev) {
        int kept = first + prev_shift;
        if(kept >= BAND_LO && kept <= BAND_HI && kept <= 52) {
            window_cost(kept, count);
            if(look_folds == 0) return kept;
        }
    }
    if(have_prev && leap < 0) {
        for(int shift = -36; shift <= 48; shift += 12) {
            int played = first + shift;
            if(played >= BAND_LO && played <= BAND_HI && played < prev_play) keep_down = true;
        }
    }
    if(have_prev && leap > 0) {
        for(int shift = -36; shift <= 48; shift += 12) {
            int played = first + shift;
            if(played >= BAND_LO && played <= BAND_HI && played > prev_play) keep_up = true;
        }
    }
    for(int shift = -36; shift <= 48; shift += 12) {
        int played = first + shift;
        if(played < BAND_LO || played > BAND_HI) continue;
        if(keep_down && played >= prev_play) continue;
        if(keep_up && played <= prev_play) continue;
        int cost = window_cost(played, count);
        if(have_prev) {
            int dist = played - prev_play;
            if(dist < 0) dist = -dist;
            cost += dist / 3;
            int kept = first + prev_shift;
            int shift_dist = played - kept;
            if(shift_dist < 0) shift_dist = -shift_dist;
            cost += shift_dist;
        }
        if(cost < best_cost || (cost == best_cost && played < best)) {
            best_cost = cost;
            best = played;
        }
    }
    return best;
}

/* The three Adagio statements step down an octave. Playing them one
 * octave above the written pitch keeps that drop inside C4-C7. */
static bool opening_statement(size_t index) {
    for(size_t i = 0; i < index; i++) {
        if(score[i].n >= 1 && ev_top(&score[i]) == 2) return false;
    }
    return true;
}

/* Bar 2's arpeggio is mapped one octave above the written chord, so the
 * held E stays at E5 instead of climbing to E6. */
static bool bar2_arpeggio(size_t index) {
    bool seen_pedal = false;
    for(size_t i = 0; i < index; i++) {
        if(score[i].n >= 1 && ev_top(&score[i]) == 2) seen_pedal = true;
        if(seen_pedal && score[i].n == 3 && ev_top(&score[i]) == 26) return false;
    }
    return seen_pedal && score[index].n >= 1;
}

static void build_play(void) {
    int prev_written = 0;
    int prev_play = 0;
    bool have = false;
    bool after_rest = false;
    for(size_t i = 0; i < SCORE_LEN; i++) {
        const Ev* ev = &score[i];
        if(ev->n == 0) {
            play_tone[i] = 0;
            have = false;
            after_rest = prev_play != 0;
            continue;
        }
        int written = ev_top(ev);
        int leap = have ? (written - prev_written) : 0;
        int abs_leap = leap < 0 ? -leap : leap;
        int played;
        if(opening_statement(i)) {
            played = fold_band(written + 12);
        } else if(bar2_arpeggio(i)) {
            played = fold_band(written + 12);
        } else if(after_rest && written == prev_written && prev_play >= 36 && prev_play <= 52) {
            played = prev_play;
        } else if(!have || abs_leap > LEAP_RESTART) {
            played = start_pitch(i, prev_written, prev_play, leap, have);
        } else {
            played = fold_band(prev_play + leap);
        }
        play_tone[i] = (uint8_t)played;
        prev_written = written;
        prev_play = played;
        have = true;
        after_rest = false;
    }

    /* A held G6 is shrill on this speaker. Drop the approach and the
     * hold an octave when that stays at or above C5. */
    for(size_t i = 0; i < SCORE_LEN; i++) {
        if(score[i].n == 0 || score[i].ms < 4000 || play_tone[i] < 55) continue;
        size_t lo = i;
        size_t hi = i;
        while(lo > 0 && score[lo - 1].n != 0) {
            int step = (int)play_tone[lo] - (int)play_tone[lo - 1];
            if(step < 0) step = -step;
            if(step > 7 || play_tone[lo - 1] < 36) break;
            lo--;
        }
        while(hi + 1 < SCORE_LEN && score[hi + 1].n != 0) {
            int step = (int)play_tone[hi + 1] - (int)play_tone[hi];
            if(step < 0) step = -step;
            if(step > 7 || play_tone[hi + 1] < 36) break;
            hi++;
        }
        bool can_drop = true;
        for(size_t n = lo; n <= hi; n++) {
            if(play_tone[n] < 36) can_drop = false;
        }
        if(!can_drop) continue;
        for(size_t n = lo; n <= hi; n++)
            play_tone[n] = (uint8_t)(play_tone[n] - 12);
    }
}

static uint8_t pitch_gain(uint8_t semi);

static uint8_t chord_semi(size_t index, uint8_t which) {
    const Ev* ev = &score[index];
    if(which >= ev->n) which = (uint8_t)(ev->n - 1);
    int shift = (int)play_tone[index] - (int)ev_top(ev);
    int semi = fold_band((int)ev->tone[which] + shift);
    /* Keep lower chord tones under the mapped top so the contour stays clear. */
    while(semi > play_tone[index] && semi - 12 >= BAND_LO)
        semi -= 12;
    return (uint8_t)semi;
}

static uint8_t pedal_hold = 0;

static void pedal_update(size_t index) {
    const Ev* ev = &score[index];
    if(ev->n == 0) {
        pedal_hold = 0;
        return;
    }
    if(ev->n == 1 && ev_top(ev) <= 4 && ev->ms >= 1500) {
        pedal_hold = (uint8_t)fold_band((int)play_tone[index]);
    }
}

static bool voice_has(const uint8_t* semi, uint8_t count, uint8_t value) {
    for(uint8_t i = 0; i < count; i++) {
        if(semi[i] == value) return true;
    }
    return false;
}

static uint8_t voice_level(uint8_t dyn, uint8_t semi, uint8_t weight) {
    static const uint8_t sustain[3] = {170, 215, 255};
    if(dyn > 2) dyn = 2;
    uint32_t level = sustain[dyn];
    level = level * pitch_gain(semi) / 255u;
    level = level * weight / 255u;
    if(level < 1) level = 1;
    if(level > 255) level = 255;
    return (uint8_t)level;
}

/* Build the sounding organ ranks: chord tones, optional pedal, opening octave. */
static uint8_t build_voices(size_t index, uint8_t dyn, uint16_t* hz, uint8_t* amp) {
    const Ev* ev = &score[index];
    uint8_t semi[TOCCATA_SYNTH_VOICES];
    uint8_t weight[TOCCATA_SYNTH_VOICES];
    uint8_t count = 0;

    for(uint8_t n = 0; n < ev->n && count < 4; n++) {
        uint8_t tone = (ev->n == 1) ? play_tone[index] : chord_semi(index, n);
        if(voice_has(semi, count, tone)) continue;
        semi[count] = tone;
        weight[count] = (n + 1u == ev->n) ? 255 : 150;
        count++;
    }

    if(ev->n == 1 && opening_statement(index) && play_tone[index] >= BAND_LO + 12) {
        uint8_t lower = (uint8_t)(play_tone[index] - 12);
        if(!voice_has(semi, count, lower) && count < TOCCATA_SYNTH_VOICES) {
            semi[count] = lower;
            weight[count] = 120;
            count++;
        }
    }

    if(pedal_hold && !voice_has(semi, count, pedal_hold) && count < TOCCATA_SYNTH_VOICES) {
        uint8_t pedal = pedal_hold;
        while(pedal < 36 && pedal + 12 <= BAND_HI)
            pedal = (uint8_t)(pedal + 12);
        if(!voice_has(semi, count, pedal)) {
            semi[count] = pedal;
            weight[count] = 110;
            count++;
        }
    }

    for(uint8_t n = 0; n < count; n++) {
        hz[n] = semi_hz(semi[n]);
        amp[n] = voice_level(dyn, semi[n], weight[n]);
    }
    return count;
}

/* Distance is in played semitones. Repeated notes 9 ms, steps 7 ms,
 * leaps 5 ms. The gap stays under 15% of the note, and under 4 ms
 * when the note itself is shorter than 40 ms. */
static uint32_t note_gap_h(size_t index, uint32_t heard_full) {
    uint32_t gap = 0;
    if(index + 1 < SCORE_LEN && score[index].n >= 1 && score[index + 1].n >= 1) {
        int a = (int)play_tone[index];
        int b = (int)play_tone[index + 1];
        int distance = a > b ? a - b : b - a;
        if(distance == 0)
            gap = 9;
        else if(distance <= 2)
            gap = 7;
        else
            gap = 5;
    }
    uint32_t cap = heard_full * 15u / 100u;
    if(gap > cap) gap = cap;
    if(heard_full < 40 && gap > 4) gap = 4;
    return gap;
}

/* Output follows volume cubed, so +1 dB is about 10^(1/60) on this value.
 * by_db[n] is that factor for n dB, scaled so +15 dB is 255 and a resonant
 * pitch (0 dB) is 143. The note starts at its sustain level. */
static uint8_t pitch_gain(uint8_t semi) {
    static const uint8_t by_db[16] = {
        143,
        149,
        154,
        160,
        167,
        173,
        180,
        187,
        194,
        202,
        210,
        218,
        227,
        236,
        245,
        255,
    };
    if(semi > 60) semi = 60;
    uint16_t hz = hz_table[semi];
    int best = 100000;
    int best_k = 1;
    for(int k = 1; k <= 8; k++) {
        int partial = k * (int)hz;
        int dist = partial - 2640;
        if(dist < 0) dist = -dist;
        int cost = dist + (k - 1) * 35;
        if(cost < best) {
            best = cost;
            best_k = k;
        }
    }
    int dist = best_k * (int)hz - 2640;
    if(dist < 0) dist = -dist;
    int db10 = 0;
    if(dist > 40) {
        db10 = (dist - 40) * 120 / 220;
        if(db10 > 120) db10 = 120;
    }
    if(best_k >= 6) db10 += 30;
    if(semi < 36) db10 += 40;
    if(hz >= 1500 && db10 > 80) db10 = 80;
    if(semi == 55) db10 -= 30;
    if(semi == 53) db10 += 30;
    if(semi == 48 || semi == 49) db10 -= 35;
    if(semi == 26 || semi == 33 || semi == 34 || semi == 58) db10 += 40;
    if(semi == 34) db10 += 30;
    if(semi == 26) db10 += 20;
    if(db10 < 0) db10 = 0;
    if(db10 > 150) db10 = 150;
    return by_db[(db10 + 5) / 10];
}

#define TREMULANT   1
#define TREM_MIN_MS 1000

/* C2 is deep red. C7, five octaves up, is blue. */
static uint8_t pitch_pos(uint16_t hz) {
    if(hz <= 65) return 0;
    if(hz >= 2093) return 255;
    uint32_t base = 65;
    uint8_t oct = 0;
    if(hz >= 1047) {
        base = 1047;
        oct = 4;
    } else if(hz >= 523) {
        base = 523;
        oct = 3;
    } else if(hz >= 262) {
        base = 262;
        oct = 2;
    } else if(hz >= 131) {
        base = 131;
        oct = 1;
    }
    uint32_t frac = ((uint32_t)hz - base) * 51u / base;
    if(frac > 50) frac = 50;
    return (uint8_t)(oct * 51u + frac);
}

static uint8_t led_level(uint32_t into) {
    if(into < 40) return 255;
    if(into >= 360) return 150;
    return (uint8_t)(255 - ((into - 40) * 105) / 320);
}

static void led_set(uint8_t red, uint8_t green, uint8_t blue) {
    furi_hal_light_set(LightRed, red);
    furi_hal_light_set(LightGreen, green);
    furi_hal_light_set(LightBlue, blue);
}

static void led_off(void) {
    led_set(0, 0, 0);
}

static void led_note(uint16_t hz, uint32_t into) {
    static const struct {
        uint8_t pos;
        uint8_t r, g, b;
    } stops[] = {
        {0, 210, 6, 0},
        {64, 220, 52, 0},
        {128, 170, 96, 8},
        {192, 64, 22, 170},
        {255, 12, 16, 230},
    };
    uint8_t pos = pitch_pos(hz);
    uint8_t level = led_level(into);
    size_t i = 1;
    while(i < (sizeof(stops) / sizeof(stops[0])) - 1 && pos > stops[i].pos)
        i++;
    uint8_t span = (uint8_t)(stops[i].pos - stops[i - 1].pos);
    uint8_t t = (uint8_t)(pos - stops[i - 1].pos);
    if(span == 0) span = 1;
    int32_t r = (int32_t)stops[i - 1].r + ((int32_t)stops[i].r - stops[i - 1].r) * t / span;
    int32_t g = (int32_t)stops[i - 1].g + ((int32_t)stops[i].g - stops[i - 1].g) * t / span;
    int32_t b = (int32_t)stops[i - 1].b + ((int32_t)stops[i].b - stops[i - 1].b) * t / span;
    if(r < 0) r = 0;
    if(g < 0) g = 0;
    if(b < 0) b = 0;
    led_set((uint8_t)(r * level / 255), (uint8_t)(g * level / 255), (uint8_t)(b * level / 255));
}

/* Score time is anchored to a tick. Pause, seek, and a tempo change
 * move the anchor, so none of those stretch the notes. */
typedef struct {
    uint32_t tick;
    uint32_t pos_u;
    uint8_t bpm;
} PlayClock;

static void clock_set(PlayClock* clock, uint32_t pos_u, uint8_t bpm) {
    clock->tick = furi_get_tick();
    clock->pos_u = pos_u;
    clock->bpm = bpm;
}

static uint32_t clock_pos(const PlayClock* clock) {
    uint32_t heard = furi_get_tick() - clock->tick;
    return clock->pos_u + (heard * clock->bpm) / 50u;
}

/* Sleep until the score reaches target_u, or until pause, seek, or exit.
 * The deadline is an absolute tick, so work done before the sleep is not
 * added on top of the note. False means the player should leave the note. */
static bool wait_until(
    ToccataApp* app,
    PlayClock* clock,
    uint32_t target_u,
    uint16_t led_hz,
    uint32_t led_into) {
    if(led_hz)
        led_note(led_hz, led_into);
    else
        led_off();

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uint8_t b = app->bpm;
    if(b < BPM_MIN) b = BPM_MIN;
    bool stop = app->stop;
    bool paused = app->paused;
    bool seek = app->seek_ms != 0;
    furi_mutex_release(app->mutex);

    if(b != clock->bpm) {
        uint32_t here = clock_pos(clock);
        clock_set(clock, here, b);
    }
    if(stop || paused || seek) {
        if(paused || stop) {
            uint32_t here = clock_pos(clock);
            clock_set(clock, here, b);
        }
        return false;
    }

    uint32_t here = clock_pos(clock);
    if(here >= target_u) return true;

    uint32_t wake_u = target_u;
    uint32_t poll = here + (15u * b) / 50u;
    if(poll > here && poll < wake_u) wake_u = poll;
    if(wake_u <= here) wake_u = here + 1;

    uint32_t heard = ((wake_u - clock->pos_u) * 50u) / b;
    if(heard == 0) heard = 1;
    uint32_t deadline = clock->tick + heard;
    uint32_t now = furi_get_tick();
    if((int32_t)(deadline - now) > 0)
        furi_delay_until_tick(deadline);
    else
        furi_delay_tick(1);
    return true;
}

/* Next score instant, at most heard_ms of wall time ahead, and not past limit. */
static uint32_t soon_u(uint32_t pos, uint8_t bpm, uint32_t heard_ms, uint32_t limit) {
    uint32_t step = (heard_ms * bpm) / 50u;
    if(step == 0) step = 1;
    uint32_t at = pos + step;
    if(at < pos || at > limit) at = limit;
    if(at <= pos) at = pos + 1;
    return at;
}

static void synth_halt(bool* live) {
    if(!*live) return;
    toccata_synth_silence();
    furi_delay_ms(12);
    toccata_synth_stop();
    furi_hal_speaker_release();
    *live = false;
}

static bool synth_wake(ToccataApp* app, bool* live, uint32_t timeout_ms) {
    if(*live) return true;
    if(!furi_hal_speaker_acquire(furi_ms_to_ticks(timeout_ms))) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->speaker_ok = false;
        furi_mutex_release(app->mutex);
        return false;
    }
    if(!toccata_synth_start()) {
        furi_hal_speaker_release();
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->speaker_ok = false;
        furi_mutex_release(app->mutex);
        return false;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->speaker_ok = true;
    furi_mutex_release(app->mutex);
    *live = true;
    return true;
}

static int32_t toccata_player(void* context) {
    ToccataApp* app = context;
    bool live = false;

    if(!synth_wake(app, &live, 1000)) {
        return 0;
    }

    const uint32_t total = note_start(SCORE_LEN);
    PlayClock clock;
    clock_set(&clock, 0, BPM_MIN);
    /* While frozen, clock.pos_u is the position and wall time does not count.
     * Pause must snapshot clock_pos() once. Reading pos_u before that snapshot
     * would jump back to the last seek or tempo change. */
    bool frozen = false;
    build_play();
    pedal_hold = 0;

    while(true) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        bool stop = app->stop;
        bool paused = app->paused;
        uint8_t volume_step = app->volume_step;
        uint8_t bpm = app->bpm;
        if(bpm < BPM_MIN) bpm = BPM_MIN;
        int32_t seek = app->seek_ms;
        app->seek_ms = 0;

        uint32_t pos;
        if(frozen) {
            if(clock.bpm != bpm) clock_set(&clock, clock.pos_u, bpm);
            pos = clock.pos_u;
        } else if(clock.bpm != bpm) {
            pos = clock_pos(&clock);
            clock_set(&clock, pos, bpm);
        } else {
            pos = clock_pos(&clock);
        }
        if(paused && !frozen) {
            clock_set(&clock, pos, bpm);
            frozen = true;
            pos = clock.pos_u;
        } else if(!paused && frozen) {
            /* The pause loop last anchored up to one poll ago. Start the
             * clock from the frozen score position, not from that old tick. */
            clock_set(&clock, pos, bpm);
            frozen = false;
        }

        if(seek != 0) {
            int32_t next = (int32_t)pos + seek;
            if(next < 0) next = 0;
            if((uint32_t)next > total) next = (int32_t)total;
            pos = (uint32_t)next;
            clock_set(&clock, pos, bpm);
            if(live) toccata_synth_silence();
            pedal_hold = 0;
            if(pos < total) {
                uint32_t seek_into = 0;
                size_t seek_i = note_at(pos, &seek_into);
                for(size_t n = 0; n <= seek_i && n < SCORE_LEN; n++)
                    pedal_update(n);
            }
            if(pos >= total) {
                app->finished = true;
                app->paused = true;
                paused = true;
                frozen = true;
            } else {
                app->finished = false;
                frozen = paused;
            }
        }

        if(stop) {
            furi_mutex_release(app->mutex);
            break;
        }

        if(pos >= total) {
            if(!app->finished) {
                app->finished = true;
                app->paused = true;
                paused = true;
                clock_set(&clock, total, bpm);
                pos = total;
                frozen = true;
            }
            if(paused) {
                frozen = true;
                app->note = SCORE_LEN;
                app->played_ms = 0;
                app->part = PartCoda;
                furi_mutex_release(app->mutex);
                synth_halt(&live);
                led_off();
                furi_delay_tick(20);
                continue;
            }
            pos = 0;
            clock_set(&clock, 0, bpm);
            app->finished = false;
            frozen = false;
            pedal_hold = 0;
        }

        uint32_t into = 0;
        size_t i = note_at(pos, &into);
        if(i >= SCORE_LEN) {
            clock_set(&clock, total, bpm);
            furi_mutex_release(app->mutex);
            continue;
        }

        app->note = i;
        app->part = ev_part(score[i].flags);
        app->played_ms = into;
        if(paused) {
            app->finished = false;
            clock_set(&clock, pos, bpm);
            furi_mutex_release(app->mutex);
            synth_halt(&live);
            led_off();
            furi_delay_tick(20);
            continue;
        }
        app->finished = false;
        furi_mutex_release(app->mutex);

        if(!synth_wake(app, &live, 200)) {
            led_off();
            furi_delay_tick(20);
            continue;
        }

        toccata_synth_set_master((uint8_t)(volume_step * 51u));

        const Ev* ev = &score[i];
        uint32_t ev_start = pos - into;
        uint32_t ev_end = ev_start + ev->ms;
        pedal_update(i);

        if(ev->n == Rest) {
            toccata_synth_silence();
            if(pos >= ev_end) continue;
            if(!wait_until(app, &clock, soon_u(pos, bpm, 20, ev_end), 0, 0)) led_off();
            continue;
        }

        uint32_t heard_full = heard_of(ev->ms, bpm);
        uint32_t gap_u = (note_gap_h(i, heard_full) * bpm) / 50u;
        if(gap_u >= ev->ms) gap_u = 0;
        uint32_t tone_end = ev_end - gap_u;

        uint32_t heard_into = heard_of(into, bpm);
        uint8_t semi = play_tone[i];
        uint16_t color_hz = semi_hz(semi);

        if(pos >= tone_end) {
            toccata_synth_silence();
            if(pos >= ev_end) continue;
            if(!wait_until(app, &clock, soon_u(pos, bpm, 10, ev_end), color_hz, heard_into)) {
                led_off();
            }
            continue;
        }

        uint16_t hz[TOCCATA_SYNTH_VOICES];
        uint8_t amp[TOCCATA_SYNTH_VOICES];
        uint8_t voices = build_voices(i, ev_dyn(ev->flags), hz, amp);
        bool held = ev->ms >= TREM_MIN_MS;
        toccata_synth_set_tremulant(TREMULANT && held);
        toccata_synth_play(hz, amp, voices);

        uint32_t target = soon_u(pos, bpm, 15, tone_end);
        if(!wait_until(app, &clock, target, color_hz, heard_into)) {
            toccata_synth_silence();
            led_off();
        }
    }

    synth_halt(&live);
    led_off();
    return 0;
}

static void toccata_draw(Canvas* canvas, void* context) {
    ToccataApp* app = context;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool paused = app->paused;
    bool finished = app->finished;
    bool speaker_ok = app->speaker_ok;
    uint8_t volume_step = app->volume_step;
    uint8_t bpm = app->bpm;
    uint8_t part = app->part;
    size_t note = app->note;
    uint32_t played_ms = app->played_ms;
    furi_mutex_release(app->mutex);
    if(bpm < BPM_MIN) bpm = BPM_MIN;

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 12, "Toccata");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 24, "Bach, BWV 565");
    char tempo[12];
    snprintf(tempo, sizeof(tempo), "%u BPM", (unsigned)bpm);
    canvas_draw_str_aligned(canvas, 126, 24, AlignRight, AlignBottom, tempo);

    if(!speaker_ok) {
        canvas_draw_str(canvas, 2, 36, "Speaker busy");
    } else if(finished) {
        canvas_draw_str(canvas, 2, 36, "End");
    } else if(paused) {
        canvas_draw_str(canvas, 2, 36, "Paused");
    } else {
        canvas_draw_str(canvas, 2, 36, part_name(part));
    }

    uint32_t total_u = note_start(SCORE_LEN);
    uint32_t pos_u = total_u;
    if(!finished && note < SCORE_LEN) pos_u = note_start(note) + played_ms;
    if(pos_u > total_u) pos_u = total_u;
    uint32_t pos = heard_of(pos_u, bpm);
    uint32_t sec = pos / 1000;
    char clock[16];
    snprintf(clock, sizeof(clock), "%u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
    canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, clock);

    char volume[12];
    snprintf(volume, sizeof(volume), "Vol %u%%", (unsigned)(volume_step * 20));
    canvas_draw_str_aligned(canvas, 126, 36, AlignRight, AlignBottom, volume);

    canvas_draw_frame(canvas, 1, 42, 126, 8);
    if(speaker_ok && total_u > 0) {
        uint8_t filled = (uint8_t)((pos_u * 122) / total_u);
        if(filled > 0) canvas_draw_box(canvas, 3, 44, filled, 4);
    }

    canvas_draw_str(canvas, 2, 62, "<> 5s   OK pause");
}

static void toccata_input(InputEvent* event, void* context) {
    ToccataApp* app = context;
    if(event->type == InputTypePress) return;
    furi_message_queue_put(app->input, event, 0);
}

int32_t toccata_app(void* args) {
    UNUSED(args);

    ToccataApp* app = malloc(sizeof(ToccataApp));
    memset(app, 0, sizeof(ToccataApp));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->volume_step = 5;
    app->bpm = 50;
    app->speaker_ok = true;
    app->part = PartToccata;

    app->viewport = view_port_alloc();
    view_port_draw_callback_set(app->viewport, toccata_draw, app);
    view_port_input_callback_set(app->viewport, toccata_input, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->viewport, GuiLayerFullscreen);

    app->thread = furi_thread_alloc_ex("Toccata", 2048, toccata_player, app);
    furi_thread_start(app->thread);

    bool running = true;
    while(running) {
        InputEvent event;
        FuriStatus status = furi_message_queue_get(app->input, &event, furi_ms_to_ticks(50));
        if(status == FuriStatusOk &&
           (event.type == InputTypeShort || event.type == InputTypeLong ||
            event.type == InputTypeRepeat)) {
            if(event.key == InputKeyBack && event.type == InputTypeShort) running = false;
            if(event.key == InputKeyOk && event.type == InputTypeShort) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->paused = !app->paused;
                furi_mutex_release(app->mutex);
            }
            if(event.key == InputKeyUp || event.key == InputKeyDown) {
                int dir = event.key == InputKeyUp ? 1 : -1;
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                if(event.type == InputTypeShort) {
                    int step = (int)app->volume_step + dir;
                    if(step < 1) step = 1;
                    if(step > 5) step = 5;
                    app->volume_step = (uint8_t)step;
                } else {
                    int tempo = (int)app->bpm + dir * BPM_STEP;
                    if(tempo < BPM_MIN) tempo = BPM_MIN;
                    if(tempo > BPM_MAX) tempo = BPM_MAX;
                    app->bpm = (uint8_t)tempo;
                }
                furi_mutex_release(app->mutex);
            }
            if((event.key == InputKeyLeft || event.key == InputKeyRight) &&
               (event.type == InputTypeShort || event.type == InputTypeRepeat)) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                int32_t step = (int32_t)(HEARD_SEEK * app->bpm / 50u);
                if(event.key == InputKeyLeft) step = -step;
                app->seek_ms += step;
                furi_mutex_release(app->mutex);
            }
        }
        view_port_update(app->viewport);
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->stop = true;
    furi_mutex_release(app->mutex);
    furi_thread_join(app->thread);
    furi_thread_free(app->thread);

    gui_remove_view_port(app->gui, app->viewport);
    view_port_free(app->viewport);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app->input);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
