// SPDX-License-Identifier: GPL-3.0-only
// Polls, a plugin: send a question with numbered answers to a channel, and count the
// replies (a message that is just the number) as they come, one vote a node, the last one
// counting. The questions are lines of /ext/apps_data/meshtastic/polls.txt,
// "Question?|answer|answer|...", made with a few to start with when it is not there.
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_text.h"
#include "../src/mt_view_header.h"

#include <gui/elements.h>
#include <storage/storage.h>

#define MT_POLLS_FILE    APP_DATA_PATH("polls.txt")
#define MT_POLLS_MAX     8
#define MT_POLLS_LINE    96
#define MT_POLLS_ANSWERS 5
#define MT_POLLS_VOTERS  48

static const char mt_polls_defaults[] = "Lunch?|Pizza|Tacos|Sushi\n"
                                        "Meet where?|Gate|Camp|Stage\n"
                                        "Ready to go?|Yes|No|5 more min\n"
                                        "How is the signal?|Great|OK|Bad\n";

typedef struct {
    const MtPluginHost* host;
    View* view;
} MtPolls;

typedef struct {
    MtModel* model;
    bool tallying;
    uint8_t count; // polls in the file
    char polls[MT_POLLS_MAX][MT_POLLS_LINE];
    uint8_t cursor;
    uint8_t channel;
    // the poll out
    uint8_t answers;
    uint32_t after_seq; // replies are messages after this one
    uint32_t voters[MT_POLLS_VOTERS];
    uint8_t votes[MT_POLLS_VOTERS]; // 1..answers
    uint8_t voter_count;
} MtPollsModel;

static void mt_polls_load(MtPollsModel* vm) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(!storage_file_exists(storage, MT_POLLS_FILE)) {
        if(storage_file_open(file, MT_POLLS_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(file, mt_polls_defaults, sizeof(mt_polls_defaults) - 1);
        }
        storage_file_close(file); // after a failed open too, as the storage wants
    }
    vm->count = 0;
    if(storage_file_open(file, MT_POLLS_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = 0;
        char c;
        while(vm->count < MT_POLLS_MAX && storage_file_read(file, &c, 1) == 1) {
            if(c == '\r') continue;
            if(c != '\n') {
                if(n < MT_POLLS_LINE - 1) vm->polls[vm->count][n++] = c;
                continue;
            }
            vm->polls[vm->count][n] = '\0';
            if(mt_text_list_count(vm->polls[vm->count], '|') >= 3) vm->count++;
            n = 0;
        }
        if(n && vm->count < MT_POLLS_MAX) {
            vm->polls[vm->count][n] = '\0';
            if(mt_text_list_count(vm->polls[vm->count], '|') >= 3) vm->count++;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

// Call with the view model's lock held. New replies since the last look, into the votes.
static void mt_polls_tally(MtPollsModel* vm) {
    MtModel* m = vm->model;
    mt_model_lock(m);
    // oldest first, so that a node's last vote is the one that stays
    for(int32_t i = m->message_count - 1; i >= 0; i--) {
        const MtMessage* msg = mt_model_message_at(m, (uint16_t)i);
        if(msg->seq <= vm->after_seq) continue;
        vm->after_seq = msg->seq;
        if(msg->status != MtMessageReceived || msg->to != MT_BROADCAST ||
           msg->channel != vm->channel) {
            continue;
        }
        const char* t = msg->text;
        if(t[0] < '1' || t[0] > '0' + vm->answers) continue;
        if(t[1] && t[1] != ' ' && t[1] != '.' && t[1] != '!' && t[1] != ')') continue;
        uint8_t vote = (uint8_t)(t[0] - '0');
        uint8_t k = 0;
        while(k < vm->voter_count && vm->voters[k] != msg->from)
            k++;
        if(k == vm->voter_count) {
            if(vm->voter_count == MT_POLLS_VOTERS) continue;
            vm->voters[vm->voter_count++] = msg->from;
        }
        vm->votes[k] = vote;
    }
    mt_model_unlock(m);
}

static void mt_polls_draw(Canvas* canvas, void* _model) {
    MtPollsModel* vm = _model;
    char line[48];
    char channel[MT_CHANNEL_NAME_LEN + 4];
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    mt_model_lock(vm->model);
    mt_model_channel_name(vm->model, vm->channel, channel, sizeof(channel));
    mt_model_unlock(vm->model);

    if(!vm->tallying) {
        snprintf(line, sizeof(line), "#%s", channel);
        mt_view_header_draw(canvas, "Poll", line);
        if(!vm->count) {
            canvas_draw_str(canvas, 0, 26, "No polls in polls.txt");
            return;
        }
        uint8_t top = vm->cursor > 3 ? vm->cursor - 3 : 0;
        for(uint8_t row = 0; row < 4 && top + row < vm->count; row++) {
            int32_t y = 13 + row * 12;
            mt_text_list_item(vm->polls[top + row], '|', 0, line, sizeof(line));
            if(top + row == vm->cursor) {
                canvas_draw_box(canvas, 0, y, 128, 12);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 2, y + 9, line);
            canvas_set_color(canvas, ColorBlack);
        }
        return;
    }

    mt_polls_tally(vm);
    snprintf(line, sizeof(line), "%u vote%s", vm->voter_count, vm->voter_count == 1 ? "" : "s");
    char question[40];
    mt_text_list_item(vm->polls[vm->cursor], '|', 0, question, sizeof(question));
    mt_view_header_draw(canvas, question, line);
    uint16_t counts[MT_POLLS_ANSWERS + 1] = {0};
    uint16_t most = 1;
    for(uint8_t k = 0; k < vm->voter_count; k++)
        counts[vm->votes[k]]++;
    for(uint8_t a = 1; a <= vm->answers; a++) {
        if(counts[a] > most) most = counts[a];
    }
    // A bar for each answer: its number, a bar as long as its share of the most, its count.
    uint8_t row_h = vm->answers > 4 ? 10 : 12;
    for(uint8_t a = 1; a <= vm->answers; a++) {
        int32_t y = 14 + (a - 1) * row_h;
        char answer[24];
        mt_text_list_item(vm->polls[vm->cursor], '|', a, answer, sizeof(answer));
        snprintf(line, sizeof(line), "%u %s", a, answer);
        for(size_t n = strlen(line); n && canvas_string_width(canvas, line) > 60;)
            line[--n] = '\0';
        canvas_draw_str(canvas, 0, y + 8, line);
        int32_t w = (int32_t)(counts[a] * 50 / most);
        if(w) canvas_draw_box(canvas, 62, y + 1, w, row_h - 3);
        snprintf(line, sizeof(line), "%u", counts[a]);
        canvas_draw_str_aligned(canvas, 127, y + 8, AlignRight, AlignBottom, line);
    }
}

static bool mt_polls_input(InputEvent* event, void* context) {
    MtPolls* p = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    bool handled = false;
    char* text = NULL;
    uint8_t channel = 0;
    with_view_model(
        p->view,
        MtPollsModel * vm,
        {
            if(vm->tallying) {
                if(event->key == InputKeyBack) { // back to the list; the plugin stays
                    vm->tallying = false;
                    handled = true;
                }
            } else if(vm->count) {
                if(event->key == InputKeyUp || event->key == InputKeyDown) {
                    vm->cursor = event->key == InputKeyUp ?
                                     (vm->cursor + vm->count - 1) % vm->count :
                                     (vm->cursor + 1) % vm->count;
                    handled = true;
                } else if(event->key == InputKeyLeft || event->key == InputKeyRight) {
                    // the channel it goes to: the radio's channels in turn
                    mt_model_lock(vm->model);
                    for(uint8_t step = 0; step < MT_CHANNEL_SLOTS; step++) {
                        vm->channel =
                            (uint8_t)((vm->channel +
                                       (event->key == InputKeyRight ? 1 : MT_CHANNEL_SLOTS - 1)) %
                                      MT_CHANNEL_SLOTS);
                        if(vm->model->channel_roles[vm->channel]) break;
                    }
                    mt_model_unlock(vm->model);
                    handled = true;
                } else if(event->key == InputKeyOk) {
                    // "Lunch? Reply 1 Pizza, 2 Tacos, 3 Sushi"
                    const char* poll = vm->polls[vm->cursor];
                    uint16_t items = mt_text_list_count(poll, '|');
                    vm->answers =
                        (uint8_t)(items - 1 > MT_POLLS_ANSWERS ? MT_POLLS_ANSWERS : items - 1);
                    text = malloc(MT_MESSAGE_LEN);
                    char item[40];
                    mt_text_list_item(poll, '|', 0, item, sizeof(item));
                    size_t n = (size_t)snprintf(text, MT_MESSAGE_LEN, "%s Reply", item);
                    for(uint8_t a = 1; a <= vm->answers && n < MT_MESSAGE_LEN; a++) {
                        mt_text_list_item(poll, '|', a, item, sizeof(item));
                        n += (size_t)snprintf(
                            text + n, MT_MESSAGE_LEN - n, "%s %u %s", a > 1 ? "," : "", a, item);
                    }
                    mt_model_lock(vm->model);
                    vm->after_seq = vm->model->message_seq;
                    mt_model_unlock(vm->model);
                    vm->voter_count = 0;
                    vm->tallying = true;
                    channel = vm->channel;
                    handled = true;
                }
            }
        },
        true);
    if(text) {
        p->host->post_text(p->host->app, MT_BROADCAST, channel, text);
        free(text);
    }
    return handled;
}

static void* mt_polls_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    MtPolls* p = malloc(sizeof(MtPolls));
    p->host = host;
    p->view = view_alloc();
    view_allocate_model(p->view, ViewModelTypeLocking, sizeof(MtPollsModel));
    with_view_model(
        p->view,
        MtPollsModel * vm,
        {
            memset(vm, 0, sizeof(MtPollsModel));
            vm->model = host->model;
            vm->channel = host->channel;
            mt_polls_load(vm);
        },
        true);
    view_set_context(p->view, p);
    view_set_draw_callback(p->view, mt_polls_draw);
    view_set_input_callback(p->view, mt_polls_input);
    return p;
}

static View* mt_polls_view(void* context) {
    return ((MtPolls*)context)->view;
}

static void mt_polls_free(void* context) {
    MtPolls* p = context;
    view_free(p->view);
    free(p);
}

static void mt_polls_tick(void* context) {
    MtPolls* p = context;
    with_view_model(p->view, MtPollsModel * vm, { UNUSED(vm); }, true);
}

static const MtPluginApi mt_polls_api = {
    .alloc = mt_polls_alloc,
    .get_view = mt_polls_view,
    .free = mt_polls_free,
    .tick = mt_polls_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_polls_ep, mt_polls_api)
