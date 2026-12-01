#include "engine.h"
#include <math.h>
#include <string.h>

/* All scheduling is relative to a monotonic clock. No sleeps or platform dependencies. */
static uint32_t rng(HamEngine* e) {
    uint32_t x = e->random;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return e->random = x;
}
static float unit(HamEngine* e) {
    return (rng(e) >> 8) / 16777216.0f;
}
static unsigned between(HamEngine* e, unsigned lo, unsigned hi) {
    return lo + (unsigned)(unit(e) * (hi - lo + 1));
}
static bool chance(HamEngine* e, unsigned percent) {
    return unit(e) * 100 < percent;
}
static bool ready(uint32_t now, uint32_t deadline) {
    return (int32_t)(now - deadline) >= 0;
}
static float pause_scale(unsigned a) {
    return powf(3.0f, 1.0f - 2.0f * a / 100.0f);
}
static uint32_t skew(HamEngine* e, unsigned lo, unsigned hi) {
    return lo + (uint32_t)((hi - lo) * unit(e) * unit(e));
}

HamProfile ham_defaults(void) {
    return (HamProfile){
        .activity = 50,
        .radius = 600,
        .duration_seconds = 600,
        .wpm_min = 100,
        .wpm_max = 130,
        .click_percent = 25,
        .line_breaks = HamBreakKeep,
        .allow_clicks = 0,
        .seed = 0};
}
static int memory_next(void* context) {
    HamMemoryText* m = context;
    return m->position < m->length ? (unsigned char)m->text[m->position++] : -1;
}
static void memory_rewind(void* context) {
    ((HamMemoryText*)context)->position = 0;
}
void ham_init_source(HamEngine* e, HamProfile profile, HamTextSource source, uint32_t seed) {
    memset(e, 0, sizeof(*e));
    e->profile = profile;
    e->random = seed ? seed : 0x9e3779b9;
    e->source = source;
    e->prev_space = true;
    e->nl_run = 3;
    e->wpm = between(e, profile.wpm_min, profile.wpm_max);
    e->episode = HamRead;
}
void ham_init(HamEngine* e, HamProfile profile, const char* text, uint32_t seed) {
    HamMemoryText memory = {.text = text, .length = strlen(text)};
    HamTextSource none = {0};
    ham_init_source(e, profile, none, seed);
    e->memory = memory;
    if(memory.length) {
        e->source = (HamTextSource){memory_next, memory_rewind, &e->memory};
    }
}
void ham_text_changed(HamEngine* e) {
    e->utf_left = e->utf_length = 0;
    e->prev_space = true;
    e->nl_run = 3;
    e->extra_nl = 0;
    e->text_failed = false;
    e->known_text = false; /* Earlier typed characters no longer match the caret context. */
    e->recent_count = 0;
}
void ham_start(HamEngine* e, uint32_t now) {
    if(!e->profile.activity || !e->source.next || e->complete) return;
    e->running = true;
    e->last_tick = now;
    e->episode = HamRead;
    e->read_start = now;
    e->due = now + 1500; /* A short settling interval after explicit start. */
    e->read_move = false;
    e->moves_remaining = 0;
}
void ham_pause(HamEngine* e) {
    e->running = false;
    e->key_down = e->click_down = false;
    e->click_pending = false;
    e->known_text = false; /* User may reposition the caret while paused. */
    e->recent_count = 0;
}
void ham_activity(HamEngine* e, unsigned activity, uint32_t now) {
    if(activity > 100) activity = 100;
    unsigned old = e->profile.activity;
    if(e->running && e->episode == HamRead && !ready(now, e->due)) {
        e->due = now + (uint32_t)((e->due - now) * pause_scale(activity) / pause_scale(old));
    }
    e->profile.activity = activity;
    if(!activity) ham_pause(e);
}

unsigned ham_duration_step(unsigned seconds, int direction) {
    static const unsigned presets[] = {300, 600, 1800, 3600, 7200};
    if(direction > 0) {
        if(!seconds) return 0;
        for(unsigned i = 0; i < 5; ++i)
            if(presets[i] > seconds) return presets[i];
        return 0;
    }
    if(!seconds) return 7200;
    for(unsigned i = 5; i > 0; --i)
        if(presets[i - 1] < seconds) return presets[i - 1];
    return 300;
}

/* A click anywhere else could land outside the text field and drop its focus, so clicks only
 * happen close to where the pointer started, which is where the user placed it. */
static float click_zone(const HamEngine* e) {
    float zone = e->profile.radius * .08f;
    return zone > HAM_CLICK_ZONE ? HAM_CLICK_ZONE : zone;
}
bool ham_click_allowed(const HamEngine* e) {
    float zone = click_zone(e);
    return e->x * e->x + e->y * e->y <= zone * zone;
}

static void read_begin(HamEngine* e, uint32_t now, bool after_typing) {
    unsigned p = between(e, 0, 99);
    unsigned quick = after_typing && e->words >= 20 ? 55 : 80;
    uint32_t duration = p < quick ? between(e, 3000, 12000) : between(e, 15000, 35000);
    e->episode = HamRead;
    e->read_start = now;
    e->due = now + (uint32_t)(duration * pause_scale(e->profile.activity));
    e->read_move = chance(e, 20);
}
/* Code points that are safe to type through the host's Unicode input: no controls, spaces,
 * invisible or bidirectional marks, surrogates, private use or non-characters. The joiners
 * U+200C and U+200D stay because Persian, Indic scripts and emoji sequences need them. */
static bool typable(uint32_t cp) {
    if(cp > 0x10FFFF || (cp & 0xFFFE) == 0xFFFE) return false;
    if(cp >= 0xF0000) return false; /* Private-use planes. */
    return cp > 0xA0 && cp != 0xAD && cp != 0x200B && !(cp >= 0x200E && cp <= 0x200F) &&
           !(cp >= 0x2000 && cp <= 0x200A) && !(cp >= 0x2028 && cp <= 0x202F) &&
           !(cp >= 0x2060 && cp <= 0x206F) && !(cp >= 0xD800 && cp <= 0xF8FF) && cp != 0xFEFF &&
           !(cp >= 0xFFF0 && cp <= 0xFFFF);
}
/* Typographic punctuation is flattened to what a US keyboard can type. Everything else becomes
 * a space unless unicode_input is on, which keeps any other character for the platform to type. */
static uint32_t utf_map(const HamEngine* e, const uint8_t* b, unsigned length) {
    if(length == 3 && b[0] == 0xE2 && b[1] == 0x80) {
        switch(b[2]) {
        case 0x98:
        case 0x99:
            return '\'';
        case 0x9C:
        case 0x9D:
            return '"';
        case 0x90:
        case 0x91:
        case 0x92:
        case 0x93:
        case 0x94:
            return '-';
        case 0xA6:
            return '.';
        }
    }
    if(e->profile.unicode_input && length >= 2 && length <= 4) {
        uint32_t cp = length == 2 ? (uint32_t)(b[0] & 0x1F) :
                      length == 3 ? (uint32_t)(b[0] & 0x0F) :
                                    (uint32_t)(b[0] & 0x07);
        for(unsigned i = 1; i < length; ++i)
            cp = (cp << 6) | (b[i] & 0x3F);
        /* Overlong encodings are not valid UTF-8 and must not become other characters. */
        uint32_t least = length == 2 ? 0x80 : length == 3 ? 0x800 : 0x10000;
        if(cp >= least && typable(cp)) return cp;
    }
    return ' ';
}
/* Decides what one line break in the file types. nl_run counts breaks since the last visible
 * character, starting high so leading blank lines are dropped. */
static char line_break(HamEngine* e) {
    if(e->nl_run < 3) ++e->nl_run;
    if(e->profile.line_breaks == HamBreakKeep) {
        if(e->nl_run > 2) return 0;
        e->prev_space = true;
        return '\n';
    }
    if(e->profile.line_breaks == HamBreakParagraphs) {
        if(e->nl_run > 2) return 0;
        if(e->nl_run == 2) {
            e->extra_nl = 1;
            e->prev_space = true;
            return '\n';
        }
    }
    if(e->prev_space) return 0;
    e->prev_space = true;
    return ' ';
}
/* Returns one printable ASCII character, '\n' or (with unicode_input) a BMP code point, or 0
 * when this raw byte produces no output. Control bytes become spaces and runs of spaces
 * collapse, so the file can never inject tabs, shortcuts or control codes. */
static uint32_t clean(HamEngine* e, uint8_t b) {
    uint32_t c;
    if(e->utf_left && (b & 0xC0) != 0x80) e->utf_left = 0; /* Interrupted sequence. */
    if(e->utf_left) {
        e->utf[e->utf_length++] = b;
        if(--e->utf_left) return 0;
        c = utf_map(e, e->utf, e->utf_length);
    } else if(b >= 0xC0) {
        e->utf[0] = b;
        e->utf_length = 1;
        e->utf_left = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1;
        return 0;
    } else if(b >= 0x80) {
        return 0; /* Stray continuation byte. */
    } else if(b == '\r') {
        return 0;
    } else if(b == '\n') {
        return line_break(e);
    } else {
        c = (b < 32 || b > 126) ? ' ' : (char)b;
    }
    if(c == ' ') {
        if(e->prev_space) return 0;
        e->prev_space = true;
    } else {
        e->prev_space = false;
        e->nl_run = 0;
    }
    return c;
}
#define HAM_SCAN_LIMIT 4096
/* The text loops. A bounded scan keeps blank or unreadable files from stalling the loop. */
static uint32_t next_char(HamEngine* e) {
    unsigned ends = 0;
    if(!e->source.next) return 0;
    if(e->extra_nl) {
        --e->extra_nl;
        return '\n';
    }
    for(unsigned scanned = 0; scanned < HAM_SCAN_LIMIT; ++scanned) {
        int raw = e->source.next(e->source.context);
        if(raw < 0) {
            if(++ends > 1) return 0;
            e->source.rewind(e->source.context);
            e->utf_left = 0;
            if(e->profile.line_breaks != HamBreakJoin && e->nl_run < 2) {
                /* Start the next pass as a new paragraph. */
                bool one_owed = e->profile.line_breaks == HamBreakKeep && e->nl_run == 1;
                e->nl_run = 2;
                e->extra_nl = one_owed ? 0 : 1;
                e->prev_space = true;
                return '\n';
            }
            if(!e->prev_space) {
                e->prev_space = true;
                return ' ';
            }
            continue;
        }
        uint32_t c = clean(e, (uint8_t)raw);
        if(c) return c;
    }
    return 0;
}
static void type_begin(HamEngine* e, uint32_t now, bool edit) {
    e->episode = edit ? HamEdit : HamType;
    e->count = e->index = e->hesitations = e->words = 0;
    if(edit && e->known_text && e->recent_count) {
        unsigned n = between(e, 1, e->recent_count);
        for(unsigned i = 0; i < n; ++i)
            e->burst[e->count++] = '\b';
        for(unsigned i = e->recent_count - n; i < e->recent_count; ++i)
            e->burst[e->count++] = e->recent[i];
        e->due = now + between(e, 400, 1200);
        return;
    }
    e->episode = HamType;
    unsigned band = between(e, 0, 99);
    unsigned target = band < 85 ? between(e, 3, 20) :
                      band < 97 ? between(e, 21, 35) :
                                  between(e, 36, 50);
    bool typo = false;
    while(e->count < HAM_BURST_MAX - 5 && e->words < target) {
        uint32_t c = next_char(e);
        if(!c) break;
        if(c == ' ' || c == '\n') ++e->words;
        if(!typo && c >= 'a' && c <= 'z' && between(e, 0, 999) < 5) {
            /* QWERTY-adjacent substitutions, then correction before continuing. */
            static const char neighbors[] = "snvfrghjokl;nmopwstuvyxcuzx";
            e->burst[e->count++] = neighbors[c - 'a'];
            e->burst[e->count++] = '\b';
            typo = true;
        }
        e->burst[e->count++] = c;
    }
    e->text_failed = !e->count;
    if(!e->count) {
        read_begin(e, now, false); /* Nothing readable right now; wait and try again. */
        return;
    }
    e->due = now + between(e, 100, 350);
}
static void point(HamEngine* e, float radius, float* x, float* y) {
    float angle = unit(e) * 6.2831853f;
    float distance = sqrtf(unit(e)) * radius;
    *x = cosf(angle) * distance;
    *y = sinf(angle) * distance;
}
static void bound(HamEngine* e, float* x, float* y) {
    float d = sqrtf(*x * *x + *y * *y);
    float r = e->profile.radius;
    if(d > r && d > 0) {
        *x *= r / d;
        *y *= r / d;
    }
}
static void
    trajectory(HamEngine* e, uint32_t now, float tx, float ty, unsigned min_ms, unsigned max_ms) {
    e->p0x = e->x;
    e->p0y = e->y;
    e->p3x = tx;
    e->p3y = ty;
    float dx = tx - e->x, dy = ty - e->y;
    float bend = (unit(e) - .5f) * .65f;
    e->p1x = e->x + dx * .3f - dy * bend;
    e->p1y = e->y + dy * .3f + dx * bend;
    e->p2x = e->x + dx * .75f - dy * bend * .5f;
    e->p2y = e->y + dy * .75f + dx * bend * .5f;
    bound(e, &e->p1x, &e->p1y);
    bound(e, &e->p2x, &e->p2y);
    e->move_start = now;
    e->move_duration = between(e, min_ms, max_ms);
    e->due = now;
}
static void move_leg(HamEngine* e, uint32_t now) {
    e->episode = HamMove;
    e->move_stage = 0;
    unsigned p = between(e, 0, 99);
    float tx, ty;
    if(p < 70) {
        /* Sharp local movements with gentle recentering, rather than an outward walk. */
        point(e, e->profile.radius * .16f, &tx, &ty);
        tx += e->x * .92f;
        ty += e->y * .92f;
    } else if(p < 95) {
        point(e, e->profile.radius * .55f, &tx, &ty);
    } else {
        /* Occasional broad sweep; no preference for the outer ring. */
        point(e, e->profile.radius * .9f, &tx, &ty);
    }
    bound(e, &tx, &ty);
    e->final_x = tx;
    e->final_y = ty;
    e->correcting = chance(e, 10);
    if(e->correcting) {
        tx += (unit(e) - .5f) * 8;
        ty += (unit(e) - .5f) * 8;
        bound(e, &tx, &ty);
    }
    trajectory(
        e,
        now,
        tx,
        ty,
        p < 70 ? 70 :
        p < 95 ? 100 :
                 130,
        p < 70 ? 150 :
        p < 95 ? 200 :
                 240);
    ++e->moves;
}
static void move_begin(HamEngine* e, uint32_t now) {
    unsigned band = between(e, 0, 99);
    unsigned count = band < 15 ? 1 : band < 75 ? between(e, 2, 3) : between(e, 4, 5);
    e->moves_remaining = count - 1;
    move_leg(e, now);
}
static void next(HamEngine* e, uint32_t now) {
    static const unsigned weights[4][4] = {
        {0, 65, 30, 5}, {55, 5, 37, 3}, {50, 50, 0, 0}, {10, 65, 25, 0}};
    HamEpisode prev = e->episode;
    if(prev == HamMove && e->moves_remaining) {
        --e->moves_remaining;
        uint32_t gap = between(e, 60, 220);
        move_leg(e, now + gap);
        e->due = now + gap;
        return;
    }
    unsigned p = between(e, 0, 99), action = 0;
    while(action < 3 && p >= weights[prev][action])
        p -= weights[prev][action++];
    if(action == HamEdit && (!e->known_text || !e->recent_count)) action = HamType;
    ++e->episodes;
    /* Slowly change speed around the session's initial pace. */
    if(chance(e, 12)) {
        int speed = (int)e->wpm + (chance(e, 50) ? 1 : -1);
        if(speed >= (int)e->profile.wpm_min && speed <= (int)e->profile.wpm_max) e->wpm = speed;
    }
    if(action == HamRead)
        read_begin(e, now, prev == HamType);
    else if(action == HamMove)
        move_begin(e, now);
    else
        type_begin(e, now, action == HamEdit);
}
static uint32_t key_interval(HamEngine* e, uint32_t c) {
    /* Five characters per word; approximately preserve WPM before extra thinking pauses. */
    float base = 12000.0f / e->wpm;
    float variation = .8f + unit(e) * .4f;
    /* Compensate for average rounding to the main loop's 10 ms tick. */
    uint32_t interval = (uint32_t)(base * variation) - 5;
    if(c == '\b') interval += between(e, 150, 600);
    if(c >= 0x80) interval += between(e, 60, 200); /* Unicode input takes a moment to compose. */
    if(c == '\n') interval += between(e, 200, 800);
    if(c == ' ') {
        if(chance(e, 8)) interval += between(e, 60, 180);
        if(e->hesitations < 1 && chance(e, 2)) {
            interval += between(e, 250, 700);
            ++e->hesitations;
        }
    }
    if((c == '.' || c == ',' || c == '?' || c == '!') && chance(e, 25))
        interval += between(e, 100, 350);
    if(e->index < e->count && e->burst[e->index] == '\b') interval += between(e, 150, 600);
    return interval;
}
HamEvent ham_tick(HamEngine* e, uint32_t now) {
    HamEvent out = {0};
    if(!e->running) return out;
    e->elapsed += now - e->last_tick;
    e->last_tick = now;
    if(e->profile.duration_seconds && e->elapsed >= e->profile.duration_seconds * 1000ULL) {
        e->elapsed = e->profile.duration_seconds * 1000;
        e->complete = true;
        ham_pause(e); /* Platform must release all held inputs when running becomes false. */
        return out;
    }
    if(e->episode == HamRead && e->read_move &&
       now - e->read_start >= (e->due - e->read_start) / 2) {
        /* At most one tiny incidental movement partway through a reading pause. */
        e->read_move = false;
        int dx = (int)between(e, 0, 4) - 2, dy = (int)between(e, 0, 4) - 2;
        float tx = e->x + dx, ty = e->y + dy;
        if(tx * tx + ty * ty <= e->profile.radius * e->profile.radius) {
            out.kind = HamMouseMove;
            out.dx = dx;
            out.dy = dy;
            e->x = tx;
            e->y = ty;
        }
        return out;
    }
    if(!ready(now, e->due)) return out;
    if(e->key_down) {
        e->key_down = false;
        out.kind = HamKeyUp;
        out.character = e->held;
        e->due = ready(now, e->next_key) ? now + 1 : e->next_key;
        return out;
    }
    if(e->click_down) {
        e->click_down = false;
        out.kind = HamClickUp;
        e->due = now + between(e, 100, 300);
        e->move_stage = 3;
        return out;
    }
    if(e->episode == HamType || e->episode == HamEdit) {
        if(e->index == e->count) {
            next(e, now);
            return out;
        }
        uint32_t c = e->burst[e->index++];
        e->held = c;
        e->key_down = true;
        e->correction_stage = skew(e, 22, 48);
        e->next_key = now + key_interval(e, c);
        e->due = now + e->correction_stage;
        out.kind = HamKeyDown;
        out.character = c;
        if(c == '\b') {
            if(e->recent_count) --e->recent_count;
        } else if(c == '\n') {
            e->recent_count = 0; /* Edits never backspace across a line break. */
            e->known_text = true;
            ++e->typed;
        } else {
            if(e->recent_count == HAM_RECENT_MAX) {
                memmove(e->recent, e->recent + 1, (HAM_RECENT_MAX - 1) * sizeof(e->recent[0]));
                --e->recent_count;
            }
            e->recent[e->recent_count++] = c;
            e->known_text = true;
            ++e->typed;
        }
    } else if(e->episode == HamRead) {
        next(e, now);
    } else if(e->move_stage == 0) {
        float t = (float)(now - e->move_start) / e->move_duration;
        if(t > 1) t = 1;
        float s = t * t * (3 - 2 * t), u = 1 - s;
        float x = u * u * u * e->p0x + 3 * u * u * s * e->p1x + 3 * u * s * s * e->p2x +
                  s * s * s * e->p3x;
        float y = u * u * u * e->p0y + 3 * u * u * s * e->p1y + 3 * u * s * s * e->p2y +
                  s * s * s * e->p3y;
        float dx_float = x - e->x, dy_float = y - e->y;
        float largest = fmaxf(fabsf(dx_float), fabsf(dy_float));
        /* Scale the whole vector: independently clipping axes distorts fast paths. */
        if(largest > 120) {
            dx_float *= 120 / largest;
            dy_float *= 120 / largest;
        }
        float next_x = e->x + dx_float, next_y = e->y + dy_float;
        bound(e, &next_x, &next_y);
        /* Rounding can exceed the continuous circular bound by <1 input count. */
        int dx = lroundf(next_x) - (int)e->x, dy = lroundf(next_y) - (int)e->y;
        e->x += dx;
        e->y += dy;
        out.kind = HamMouseMove;
        out.dx = dx;
        out.dy = dy;
        e->due = now + between(e, 10, 20);
        if(t >= 1 && fabsf(e->x - e->p3x) <= .5f && fabsf(e->y - e->p3y) <= .5f) {
            if(e->correcting) {
                e->correcting = false;
                trajectory(e, now + 50, e->final_x, e->final_y, 80, 200);
                e->due = now + 50;
            } else {
                e->move_stage = 1;
                e->due = now + between(e, 80, 220);
            }
        }
    } else if(e->move_stage == 1) {
        bool returned = e->click_pending;
        e->click_pending = false;
        bool wants_click = e->profile.allow_clicks &&
                           (returned || chance(e, e->profile.click_percent));
        if(wants_click && ham_click_allowed(e)) {
            out.kind = HamClickDown;
            e->click_down = true;
            e->known_text = false;
            e->recent_count = 0;
            e->due = now + between(e, 60, 140);
            ++e->clicks;
        } else if(wants_click) {
            /* Walk back near the starting point first, then click there. */
            float tx, ty;
            point(e, click_zone(e) * .5f, &tx, &ty);
            e->click_pending = true;
            e->correcting = false;
            e->move_stage = 0;
            trajectory(e, now, tx, ty, 130, 240);
        } else
            next(e, now);
    } else
        next(e, now);
    return out;
}
const char* ham_episode_name(const HamEngine* e) {
    if(e->complete) return "Finished";
    if(!e->running) return "Paused";
    if(e->text_failed) return "No text";
    static const char* names[] = {"Typing", "Reading", "Moving", "Editing"};
    return names[e->episode];
}
