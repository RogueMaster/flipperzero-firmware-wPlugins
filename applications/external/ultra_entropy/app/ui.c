/* Screen drawing. No firmware dependencies beyond the Canvas API, so the
 * screen emulator in tests/emu renders it on a PC.
 * SPDX-License-Identifier: MIT */
#include "app_types.h"

#include <gui/canvas.h>
#include <stdio.h>
#include <string.h>

static const char* const out_names[OutCount] = {
    "USB stream",
    "SD 1 MB",
    "SD 16 MB",
    "SD 128 MB",
    "Raw dump",
    "CryptoPro gamma",
    "Key",
    "Password",
    "Diceware",
    "Dice",
    "Yes / No"};
static const uint32_t out_sd_mb[OutCount] = {0, 1, 16, 128, 0, 0, 0, 0, 0, 0, 0};
static const char* const src_names[SrcCount] =
    {"RNG", "Jitter", "Sub-GHz", "RSSI", "ADC", "IR", "Geiger", "ESP32 RNG", "Wi-Fi"};

uint32_t out_choice_sd_mb(OutChoice out) {
    return out < OutCount ? out_sd_mb[out] : 0;
}

bool out_choice_screen(OutChoice out) {
    return out >= OutKey && out < OutCount;
}

const char* out_choice_name(OutChoice out) {
    return out < OutCount ? out_names[out] : "?";
}

bool settings_row_live(SettingsRow row) {
    return row != RowOut && row != RowMode;
}

static void fmt_bytes(char* buf, size_t len, uint64_t b) {
    if(b < 1024u) {
        snprintf(buf, len, "%luB", (unsigned long)b);
    } else if(b < 1024u * 1024u) {
        snprintf(buf, len, "%luK", (unsigned long)(b / 1024u));
    } else {
        uint64_t tenths = b * 10u / (1024u * 1024u);
        snprintf(
            buf, len, "%lu.%luM", (unsigned long)(tenths / 10u), (unsigned long)(tenths % 10u));
    }
}

static void fmt_rate(char* buf, size_t len, uint32_t per_s, const char* unit) {
    if(per_s < 10000u) {
        snprintf(buf, len, "%lu%s/s", (unsigned long)per_s, unit);
    } else {
        snprintf(buf, len, "%luk%s/s", (unsigned long)(per_s / 1000u), unit);
    }
}

static void draw_selftest_failure(Canvas* canvas, SelftestResult r) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignBottom, "SELF-TEST FAILED");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, "Known-answer test:");
    canvas_draw_str_aligned(canvas, 64, 35, AlignCenter, AlignBottom, selftest_name(r));
    canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, "Output is disabled.");
    canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, "Back: exit");
}

static const char* run_text(RunState run) {
    switch(run) {
    case RunIdle:
        return "OK: start";
    case RunUsbWaitHost:
        return "USB: open the port";
    case RunUsbBlocked:
        return "USB: host paused";
    case RunActive:
        return NULL; /* drawn with numbers */
    case RunNoEntropy:
        return "Waiting for entropy";
    case RunDone:
        return "Done. OK: again";
    case RunError:
        return "SD error";
    case RunResult:
        return NULL;
    }
    return "";
}

/* Geiger board detection, short form for the grid */
static const char* geiger_grid_text(GeigerState g) {
    switch(g) {
    case GeigerSearching:
        return "?";
    case GeigerNoBoard:
        return "no";
    case GeigerLost:
        return "?";
    case GeigerBusy:
        return "!";
    default:
        return "--";
    }
}

/* Wi-Fi board link, short form for the grid */
static const char* link_grid_text(LinkState l) {
    switch(l) {
    case LinkProbing:
    case LinkLost:
        return "?";
    case LinkNoBoard:
        return "no";
    case LinkBusy:
        return "!";
    default:
        return "--";
    }
}

/* Source state in the 3x3 grid: "--" when its hardware is not running */
static const char* src_state_text(const Stats* st, SourceId id) {
    if(id == SrcGeiger && st->geiger != GeigerConnected) return geiger_grid_text(st->geiger);
    if((id == SrcEspRng || id == SrcEspWifi) && st->esp.state != LinkConnected) {
        return link_grid_text(st->esp.state);
    }
    if(!st->src_active[id]) return "--";
    switch(st->src_state[id]) {
    case GuardStartup:
        return "...";
    case GuardOk:
        return "ok";
    case GuardFailed:
        return "!";
    case GuardDisabled:
        return "x";
    }
    return "?";
}

static void
    row_text(const Settings* set, SettingsRow row, const char** label, const char** value) {
    switch(row) {
    case RowOut:
        *label = "Out";
        *value = out_choice_name((OutChoice)set->out);
        break;
    case RowMode:
        if(set->out == OutRaw) {
            *label = "Source";
            *value = set->dump_src < SrcCount ? src_names[set->dump_src] : "?";
        } else if(set->out == OutGamma) {
            static char keys_text[16];
            snprintf(
                keys_text, sizeof(keys_text), "%u", kpim_key_counts[set->gamma_keys % KPIM_COUNTS]);
            *label = "Keys";
            *value = keys_text;
        } else if(set->out == OutKey) {
            *label = "Format";
            *value = key_format_name((KeyFormat)set->key_fmt);
        } else if(set->out == OutPassword) {
            static char len_text[16];
            snprintf(
                len_text,
                sizeof(len_text),
                "%u chars",
                password_lengths[set->pw_len % PASSWORD_LENGTHS]);
            *label = "Length";
            *value = len_text;
        } else if(set->out == OutDiceware) {
            static char words_text[16];
            snprintf(
                words_text,
                sizeof(words_text),
                "%u words",
                diceware_word_counts[set->dw_words % DICEWARE_COUNTS]);
            *label = "Words";
            *value = words_text;
        } else if(set->out == OutDice) {
            static char die_text[12];
            snprintf(die_text, sizeof(die_text), "D%u", dice_sides[set->die % DICE_COUNT]);
            *label = "Die";
            *value = die_text;
        } else if(set->out == OutYesNo) {
            *label = "Mode";
            *value = "TRNG";
        } else {
            *label = "Mode";
            *value = set->mode == GenModeTrng ? "TRNG" : "DRBG";
        }
        break;
    case RowRadio:
        *label = "Radio";
        *value = radio_freq_name((RadioFreq)set->radio);
        break;
    case RowIr:
        *label = "IR mode";
        *value = set->ir ? "On" : "Off";
        break;
    case RowGeiger:
        *label = "Geiger";
        *value = geiger_mode_name((GeigerMode)set->geiger);
        break;
    case RowClicks:
        *label = "Clicks";
        *value = set->clicks ? "On" : "Off";
        break;
    case RowWifi:
        *label = "Wi-Fi board";
        *value = board_mode_name((BoardMode)set->esp);
        break;
    case RowWifiNoise:
        *label = "Board noise";
        *value = set->esp_noise == EspModeAdc ? "ADC" : "Wi-Fi";
        break;
    default:
        *label = "";
        *value = "";
        break;
    }
}

/* Text in the monospaced font, 21 characters a line. Words are kept
 * whole when the text has spaces (diceware); keys and passwords are cut
 * at the line width. */
static void draw_wrapped(Canvas* canvas, const char* text, int y0, int max_lines) {
    const size_t cols = 21;
    char line[24];
    const char* p = text;
    /* Text without spaces (keys, passwords) is cut into equal lines, so a
     * 64-char hex key shows as 4 x 16 instead of 3 x 21 plus one char. */
    const bool words = strchr(text, ' ') != NULL;
    size_t total = strlen(text);
    size_t per_line = cols;
    if(!words && total > cols) {
        size_t lines = (total + cols - 1) / cols;
        per_line = (total + lines - 1) / lines;
    }
    for(int l = 0; l < max_lines && *p; l++) {
        size_t n = strlen(p);
        if(n > per_line) {
            n = per_line;
            if(words) {
                size_t cut = cols;
                while(cut > 0 && p[cut] != ' ')
                    cut--;
                if(cut > 0) n = cut;
            }
        }
        memcpy(line, p, n);
        line[n] = 0;
        canvas_draw_str_aligned(canvas, 64, y0 + l * 10, AlignCenter, AlignBottom, line);
        p += n;
        while(*p == ' ')
            p++;
    }
    memset(line, 0, sizeof(line));
}

static void draw_result(Canvas* canvas, const UiModel* m) {
    const Stats* st = &m->stats;
    const Settings* set = &m->settings;
    char line[48];
    const char* name = out_choice_name(st->out);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 8, name);
    canvas_set_font(canvas, FontSecondary);
    const char* label;
    const char* value;
    row_text(set, RowMode, &label, &value);
    if(st->out != OutYesNo)
        canvas_draw_str_aligned(canvas, 127, 8, AlignRight, AlignBottom, value);
    canvas_draw_line(canvas, 0, 10, 127, 10);

    if(st->out == OutDice || st->out == OutYesNo) {
        if(st->out == OutDice) {
            canvas_set_font(canvas, FontBigNumbers);
        } else {
            canvas_set_font(canvas, FontPrimary);
        }
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignCenter, st->result);
    } else {
        canvas_set_font(canvas, FontKeyboard);
        draw_wrapped(canvas, st->result, 22, 4);
    }

    canvas_set_font(canvas, FontSecondary);
    snprintf(
        line,
        sizeof(line),
        "%lu.%lu bits",
        (unsigned long)(st->result_decibits / 10u),
        (unsigned long)(st->result_decibits % 10u));
    canvas_draw_str(canvas, 0, 63, line);
    canvas_draw_str_aligned(canvas, 127, 63, AlignRight, AlignBottom, "OK: new  Back");
}

void ui_draw(Canvas* canvas, const UiModel* m) {
    canvas_clear(canvas);
    if(m->selftest != SelftestOk) {
        draw_selftest_failure(canvas, m->selftest);
        return;
    }
    if(m->stats.run == RunResult) {
        draw_result(canvas, m);
        return;
    }

    const Stats* st = &m->stats;
    const Settings* set = &m->settings;
    const bool running = st->run != RunIdle && st->run != RunDone && st->run != RunError &&
                         st->run != RunResult;
    char line[64], a[24], b[24];

    canvas_set_font(canvas, FontSecondary);

    /* Top line: pool credit (bits of the 320 a block needs), credit rate, run state */
    snprintf(
        line,
        sizeof(line),
        "%lu/%lub",
        (unsigned long)(st->pool_credit_mbits / 1000u),
        (unsigned long)(POOL_BLOCK_MBITS / 1000u));
    canvas_draw_str(canvas, 0, 8, line);
    if(set->mode == GenModeDrbg && set->out != OutRaw && set->out != OutGamma &&
       !st->drbg_seeded) {
        snprintf(a, sizeof(a), "unseeded");
    } else {
        fmt_rate(a, sizeof(a), m->credit_rate, "b");
    }
    canvas_draw_str_aligned(canvas, 104, 8, AlignRight, AlignBottom, a);
    canvas_draw_str_aligned(canvas, 127, 8, AlignRight, AlignBottom, running ? "RUN" : "IDLE");
    canvas_draw_line(canvas, 0, 10, 127, 10);

    /* Sources: 3 columns x 3 rows */
    for(int i = 0; i < SrcCount; i++) {
        const int x = (i % 3) * 44;
        const int y = 18 + (i / 3) * 8;
        canvas_draw_str(canvas, x, y, source_short_name((SourceId)i));
        canvas_draw_str_aligned(
            canvas, x + 38, y, AlignRight, AlignBottom, src_state_text(st, (SourceId)i));
    }

    /* Settings: two of RowCount rows visible, boxes at y 35..43 and 44..52 */
    uint8_t top = m->row > 0 ? (uint8_t)(m->row - 1u) : 0u;
    if(top > RowCount - 2u) top = RowCount - 2u;
    for(uint8_t i = 0; i < 2; i++) {
        const SettingsRow row = (SettingsRow)(top + i);
        const int y = 43 + 9 * i;
        const char* label;
        const char* value;
        row_text(set, row, &label, &value);
        if(row == m->row) {
            canvas_draw_box(canvas, 0, y - 8, 125, 9);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 2, y, label);
        const bool editable = !running || settings_row_live(row);
        snprintf(line, sizeof(line), editable ? "< %s >" : "%s", value);
        canvas_draw_str_aligned(canvas, 123, y, AlignRight, AlignBottom, line);
        canvas_set_color(canvas, ColorBlack);
    }
    /* Scroll position */
    canvas_draw_line(canvas, 127, 35, 127, 52);
    canvas_draw_box(canvas, 126, 35 + top * 18 / RowCount, 2, 18 * 2 / RowCount);

    /* Status */
    const char* text = run_text(st->run);
    if(st->run == RunError && strcmp(st->result, RESULT_ERR_NO_LIST) == 0) text = "No word list";
    if(st->run == RunIdle && out_choice_screen((OutChoice)set->out)) text = "OK: show";
    if(st->run == RunDone && st->out == OutGamma && st->file_name[0]) {
        snprintf(line, sizeof(line), "Done: %s", st->file_name);
        text = line;
    }
    const bool idle = st->run == RunIdle || st->run == RunDone || st->run == RunError;
    if(idle && (m->row == RowWifi || m->row == RowWifiNoise)) {
        const EspInfo* e = &st->esp;
        switch(e->state) {
        case LinkProbing:
            canvas_draw_str(canvas, 0, 62, "Wi-Fi board: searching...");
            break;
        case LinkConnected:
            snprintf(
                line,
                sizeof(line),
                "Noise: %s, ok %lu/%lu",
                esp_noise_name(e->status.noise),
                (unsigned long)e->rng_gated,
                (unsigned long)e->rng_frames);
            canvas_draw_str(canvas, 0, 62, line);
            break;
        case LinkLost:
            canvas_draw_str(canvas, 0, 62, "Board lost. Retrying...");
            break;
        case LinkNoBoard:
            canvas_draw_str(canvas, 0, 62, "No board. Hold OK: retry");
            break;
        case LinkBusy:
            canvas_draw_str(canvas, 0, 62, "UART busy. Hold OK: retry");
            break;
        default:
            canvas_draw_str(canvas, 0, 62, "Wi-Fi board off");
            break;
        }
    } else if(idle && (m->row == RowGeiger || m->row == RowClicks)) {
        switch(st->geiger) {
        case GeigerSearching:
            canvas_draw_str(canvas, 0, 62, "Geiger: searching...");
            break;
        case GeigerConnected:
        case GeigerLost:
            snprintf(
                line,
                sizeof(line),
                "%s %lu pulses %lu cpm",
                st->geiger == GeigerLost ? "Lost" : "Geiger",
                (unsigned long)st->geiger_pulses,
                (unsigned long)st->geiger_cpm);
            canvas_draw_str(canvas, 0, 62, line);
            break;
        case GeigerNoBoard:
            canvas_draw_str(canvas, 0, 62, "No board. Hold OK: retry");
            break;
        case GeigerBusy:
            canvas_draw_str(canvas, 0, 62, "TIM17 busy. Hold OK: retry");
            break;
        default:
            canvas_draw_str(canvas, 0, 62, "Geiger off");
            break;
        }
    } else if(text) {
        canvas_draw_str(canvas, 0, 62, text);
    } else if(st->out == OutRaw && !st->src_active[st->dump_src]) {
        const char* why = st->dump_src == SrcIr      ? "Raw: turn IR mode on" :
                          st->dump_src == SrcGeiger  ? "Raw: no Geiger board" :
                          st->dump_src == SrcEspWifi ? "Raw: no Wi-Fi noise" :
                          st->dump_src == SrcEspRng  ? "Raw: no Wi-Fi board" :
                                                       "Raw: turn the radio on";
        canvas_draw_str(canvas, 0, 62, why);
    } else if(st->out == OutRaw) {
        unsigned pct = st->out_target ? (unsigned)(st->out_bytes * 100u / st->out_target) : 0;
        fmt_rate(b, sizeof(b), m->out_rate, "");
        snprintf(line, sizeof(line), "Raw %s %u%% %s", source_short_name(st->dump_src), pct, b);
        canvas_draw_str(canvas, 0, 62, line);
    } else {
        fmt_bytes(a, sizeof(a), st->out_bytes);
        fmt_rate(b, sizeof(b), m->out_rate, "B");
        if(st->out_target) {
            unsigned pct = (unsigned)(st->out_bytes * 100u / st->out_target);
            snprintf(line, sizeof(line), "SD %u%% %s", pct, b);
        } else {
            snprintf(line, sizeof(line), "USB %s %s", a, b);
        }
        canvas_draw_str(canvas, 0, 62, line);
    }
}
