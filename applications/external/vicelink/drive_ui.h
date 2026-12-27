#pragma once
#define ROAD_MAGIC 0x58
static const char* const road_files[] = {SAVE_DIR "/road0.dat", SAVE_DIR "/road1.dat"};

static void load_road(Trip* t) {
    bool found = false;
    for(unsigned i = 0; i < 2; ++i) {
        RoadBook b;
        if(saved_struct_load(road_files[i], &b, sizeof(b), ROAD_MAGIC, 1) && valid_book(&b) &&
           (!found || (int32_t)(b.revision - t->book.revision) > 0)) {
            t->book = b;
            found = true;
        }
    }
}
static bool store_road(Trip* t) {
    RoadBook verify;
    const char* path = road_files[(++t->book.revision) & 1];
    if(saved_struct_save(path, &t->book, sizeof(t->book), ROAD_MAGIC, 1) &&
       saved_struct_load(path, &verify, sizeof(verify), ROAD_MAGIC, 1) &&
       !memcmp(&t->book, &verify, sizeof(verify))) {
        t->save = false;
        return true;
    }
    --t->book.revision;
    return false;
}
static void sprint_line(Canvas* c, Model* m, int y, const char* key, unsigned ms) {
    char text[24];
    label(c, 3, y, key);
    if(ms) {
        unsigned tenths = (ms + 50) / 100;
        snprintf(text, sizeof(text), "%u.%u %s", tenths / 10, tenths % 10, TR("С", "S"));
        end_label(c, y, text);
    } else
        end_label(c, y, "--");
}
static void draw_trip(Canvas* c, Model* m) {
    Trip* t = trip(m);
    RoadBook* b = &t->book;
    char text[32];
    if(m->road_page == 0) {
        strip(c, 0, TR("РАЗГОН", "SPRINT"), "0-100");
        sprint_line(c, m, 23, TR("ПОСЛЕДНИЙ", "LAST"), b->last);
        sprint_line(c, m, 35, TR("РЕКОРД", "BEST"), b->best);
        if(t->racing && t->valid)
            sprint_line(c, m, 48, TR("СЕЙЧАС", "NOW"), t->previous - t->started);
        else
            middle(
                c,
                48,
                !playing(m)       ? TR("НУЖНА ИГРА", "GAME REQUIRED") :
                !m->frame.driving ? TR("НУЖНА МАШИНА", "GET IN A CAR") :
                t->armed          ? TR("СТАРТУЙ!", "GO!") :
                                    TR("ОСТАНОВИСЬ", "STOP TO ARM"));
    } else if(m->road_page == 1) {
        strip(c, 0, TR("ИСПЫТАНИЯ", "CHALLENGES"), m->frame.mode == 'D' ? "DEMO" : "");
        const char* tasks[] = {
            TR("0-100 ЗА 10 С", "0-100 IN 10S"),
            TR("50-100  30 С", "50-100  30S"),
            TR("ОТОРВАТЬСЯ", "LOSE THE COPS")};
        for(unsigned i = 0; i < 3; i++) {
            int y = 23 + 12 * i;
            label(c, 3, y, tasks[i]);
            if(b->awards & (1u << i))
                star(c, 119, y - 4, 4);
            else if(i == 1 && t->smooth) {
                snprintf(
                    text, sizeof(text), "%lu", (unsigned long)((t->previous - t->cruising) / 1000));
                end_label(c, y, text);
            } else
                end_label(c, y, "-");
        }
    } else {
        static const Line titles[EventCount] = {
            {"ПОГОНЯ", "CHASE"},
            {"УШЛИ ОТ ПОГОНИ", "ESCAPED"},
            {"РАЗГОН", "SPRINT"},
            {"РОВНЫЙ ХОД", "SMOOTH RIDE"},
            {"ТОРМОЖЕНИЕ", "HARD BRAKE"},
            {"МОТОР", "ENGINE HIT"}};
        static const Line comments[2][EventCount] = {
            {{"У НАС ХВОСТ!", "WE HAVE COMPANY!"},
             {"ТЫ ВИДЕЛ ИХ ЛИЦА?", "SEE THEIR FACES?"},
             {"ЕЩЕ РАЗОК, МИЛЫЙ?", "AGAIN, HANDSOME?"},
             {"ВОТ ТАК МНЕ НРАВИТСЯ", "JUST HOW I LIKE IT"},
             {"МОЙ КОФЕ!", "MY COFFEE!"},
             {"БЕРЕГИ МАШИНУ!", "EASY ON THE CAR!"}},
            {{"ДЕРЖИСЬ, Я РЯДОМ.", "STAY CLOSE."},
             {"ЧИСТО. МОЖНО ВЫДОХНУТЬ.", "ALL CLEAR. BREATHE."},
             {"ТЫ МЕНЯ ОБОГНАЛА.", "YOU BEAT ME."},
             {"МОГУ ДАЖЕ ВЗДРЕМНУТЬ.", "I COULD TAKE A NAP."},
             {"РЕМЕНЬ ПРИГОДИЛСЯ.", "GOOD THING I BUCKLED UP."},
             {"СЛЫШИШЬ ЭТОТ СТУК?", "HEAR THAT KNOCK?"}}};
        if(!b->count) {
            strip(c, 0, TR("СОБЫТИЯ", "EVENTS"), "");
            middle(c, 33, TR("ПОКА ПУСТО", "NO EVENTS YET"));
        } else {
            RoadEvent e = b->log[m->road_index % b->count];
            short_date(text, sizeof(text), e.when, true);
            strip(c, 0, name(m, 3 - e.hero), text);
            if(e.event == Run100)
                sprint_line(c, m, 23, "0-100", e.value);
            else
                middle(c, 23, TX(titles[e.event]));
            two_lines(c, 36, TX(comments[e.hero - 1][e.event]));
            snprintf(text, sizeof(text), "< 3/3   ^ %u/%u v >", m->road_index + 1, b->count);
            middle(c, 62, text);
            return;
        }
    }
    page_no(c, m->road_page, 3);
}
