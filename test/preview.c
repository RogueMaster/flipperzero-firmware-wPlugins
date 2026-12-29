// Every screen with typical and worst-case values, for Ink's PC renderer:
//   cd ../flipper-ink && SCREENS=../flipper-paxton-scribe/test/preview.c sh host/build.sh
#include "screens.h"
#include "../paxton_draw.c"
#include "../paxton_fob.c"

#include "sample_fob.h"
#define net2 sample_fob

static void show(Canvas* c, PaxtonScreen screen) {
    paxton_draw(c, &screen);
}
static void s_wait(Canvas* c, uint32_t p) {
    show(c, (PaxtonScreen){.kind = PaxtonScreenRead, .waited = p % NOTHING_AFTER});
}
static void s_nothing(Canvas* c, uint32_t p) {
    show(c, (PaxtonScreen){.kind = PaxtonScreenRead, .waited = NOTHING_AFTER + p});
}
static void s_weak(Canvas* c, uint32_t p) {
    show(
        c,
        (PaxtonScreen){
            .kind = PaxtonScreenRead,
            .heard = true,
            .pages = 2,
            .waited = HINT_AFTER + p,
            .fob.known = 0x02});
}
static void s_still(Canvas* c, uint32_t p) {
    show(
        c,
        (PaxtonScreen){
            .kind = PaxtonScreenRead,
            .heard = true,
            .pages = 8,
            .waited = p % HINT_AFTER,
            .fob.known = 0x1F});
}
static void s_part(Canvas* c, uint32_t p) {
    show(
        c,
        (PaxtonScreen){
            .kind = PaxtonScreenRead,
            .heard = true,
            .pages = 7,
            .waited = HINT_AFTER + p,
            .fob.known = 0xDF});
}
static void fob(Canvas* c, PaxtonFob f, PaxtonKeys keys, PaxtonScreenKind kind, InkList list) {
    PaxtonScreen screen = {.kind = kind, .fob = f, .keys = keys, .list = list};
    paxton_fob_info(&f, &screen.info);
    paxton_draw(c, &screen);
}
static void s_fob(Canvas* c, uint32_t p) {
    fob(c, net2, (PaxtonKeys){"Back", "Save", "More"}, PaxtonScreenFob, (InkList){0});
}
static void s_saved(Canvas* c, uint32_t p) {
    fob(c, net2, (PaxtonKeys){"Back", "Export", "More"}, PaxtonScreenFob, (InkList){0});
}
static void s_long(Canvas* c, uint32_t p) {
    PaxtonFob part = net2;
    part.known = 0xFB;
    PaxtonScreen screen = {.kind = PaxtonScreenFob, .fob = part, .keys = {"Back", "Save", "More"}};
    paxton_fob_info(&net2, &screen.info);
    strcpy(screen.info.title, "Net2 magstripe card");
    strcpy(screen.info.number, "88888888");
    screen.info.has_em4100 = false;
    paxton_draw(c, &screen);
}
static void s_memory(Canvas* c, uint32_t p) {
    PaxtonFob f = net2;
    f.known = 0xFB;
    fob(c, f, (PaxtonKeys){0}, PaxtonScreenMemory, (InkList){1, 0});
}
static void message(Canvas* c, PaxtonMessage m, PaxtonKeys keys) {
    show(c, (PaxtonScreen){.kind = PaxtonScreenMessage, .message = m, .keys = keys});
}
#define MESSAGE(name, id, ...)                                  \
    static void s_##name(Canvas* c, uint32_t p) {               \
        message(c, PaxtonMessage##id, (PaxtonKeys)__VA_ARGS__); \
    }
MESSAGE(talks, TalksFirst, {"Back", "Retry", NULL})
MESSAGE(memory_full, NoMemory, {"Back", NULL, NULL})
MESSAGE(no_number, NoNumber, {"Back", "Save", "More"})
MESSAGE(stored, Saved, {NULL, "Done", NULL})
MESSAGE(exported, Exported, {NULL, "Done", NULL})
MESSAGE(exists, ExportedBefore, {NULL, "Done", NULL})

const InkScreen ink_screens[] = {
    {"wait", "Paxton Scribe", s_wait},
    {"nothing", "Paxton Scribe", s_nothing},
    {"weak", "Paxton Scribe", s_weak},
    {"still", "Paxton Scribe", s_still},
    {"part", "Paxton Scribe", s_part},
    {"fob", "Paxton Scribe", s_fob},
    {"saved", "Paxton Scribe", s_saved},
    {"long", "Paxton Scribe", s_long},
    {"memory", "Paxton Scribe", s_memory},
    {"talks", "Paxton Scribe", s_talks},
    {"nomem", "Paxton Scribe", s_memory_full},
    {"nonumber", "Paxton Scribe", s_no_number},
    {"stored", "Paxton Scribe", s_stored},
    {"exported", "Paxton Scribe", s_exported},
    {"exists", "Paxton Scribe", s_exists},
};
const uint8_t ink_screens_count = COUNT_OF(ink_screens);
