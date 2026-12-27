#pragma once
// Local-only views share the same model in offline, live and isolated demo modes.
static Story* personal(Model* m) {
    return story(current_profile(m), m->role);
}
static const char* goal_name(Model* m, unsigned goal) {
    return goal == GoalCare ? TR("НЕЖНОСТЬ", "AFFECTION") :
           goal == GoalKiss ? TR("ПОЦЕЛУЙ", "A KISS") :
                              TR("ПЕРЕПИСКА", "CHAT");
}
static void short_date(char* out, size_t len, uint32_t stamp, bool clock) {
    if(!stamp) {
        snprintf(out, len, "0.4");
        return;
    }
    DateTime dt;
    datetime_timestamp_to_datetime(stamp, &dt);
    if(clock)
        snprintf(
            out,
            len,
            "%02u.%02u %02u:%02u",
            (unsigned)dt.day,
            (unsigned)dt.month,
            (unsigned)dt.hour,
            (unsigned)dt.minute);
    else
        snprintf(
            out,
            len,
            "%02u.%02u.%02u",
            (unsigned)dt.day,
            (unsigned)dt.month,
            (unsigned)dt.year % 100);
}
static void remaining(Model* m, char* out, size_t len) {
    uint32_t due = personal(m)->deadline;
    unsigned mins = due > m->now ? (due - m->now + 59) / 60 : 0;
    snprintf(out, len, "%u:%02u", mins / 60, mins % 60);
}
static void page_no(Canvas* c, unsigned index, unsigned count) {
    char text[24];
    snprintf(text, sizeof(text), "< %u/%u >", index + 1, count);
    middle(c, 62, text);
}
static const char* notice_line(Model* m) {
    switch(m->toast) {
    case SleepNotice:
        return TR("ТИШЕ, Я СПЛЮ", "LET ME SLEEP");
    case DarkNotice:
        return TR("С 20:00 ДО 06:00", "20:00 TO 06:00");
    case LockedNotice:
        return TR("ПОКА ЗАКРЫТО", "STILL LOCKED");
    case PromiseNotice:
        return TR("СЛОВО ДАНО. 3 Ч.", "PROMISE SET. 3H");
    case NoSleepNotice:
        return TR("СНАЧАЛА ОБЕЩАНИЕ", "PROMISE FIRST");
    case StaleNotice:
        return TR("ПИСЬМО ИЗМЕНИЛОСЬ", "MESSAGE CHANGED");
    case PromiseDone:
        return TR("СЛОВО СДЕРЖАНО", "PROMISE KEPT");
    case NewBadge:
        return TR("НОВАЯ НАГРАДА", "NEW BADGE");
    case NewItem:
        return TR("НОВОЕ В АЛЬБОМЕ", "NEW KEEPSAKE");
    case HealedNotice:
        return TR("ВЫ ПОМИРИЛИСЬ", "MADE UP");
    default:
        return "";
    }
}
static void draw_hub(Canvas* c, Model* m) {
    Story* s = personal(m);
    char mail[40], goal[42], time[16];
    remaining(m, time, sizeof(time));
    snprintf(mail, sizeof(mail), "%s%s", TR("ПИСЬМА", "INBOX"), s->unread ? "  +1" : "");
    snprintf(goal, sizeof(goal), "%s %s", TR("ОБЕЩАНИЕ", "PROMISE"), s->goal ? time : "");
    const char* titles[] = {
        TR("ДЕЙСТВИЯ", "ACTIONS"),
        mail,
        goal,
        TR("НАЕДИНЕ", "JUST US"),
        TR("НОЧНЫЕ БЕСЕДЫ", "AFTER DARK"),
        TR("АЛЬБОМ", "ALBUM"),
        TR("НАГРАДЫ", "BADGES"),
        TR("ДНЕВНИК", "JOURNAL")};
    strip(c, 0, name(m, m->role), name(m, 3 - m->role));
    canvas_set_color(c, ColorWhite);
    canvas_draw_line(c, 58, 5, 69, 5);
    canvas_draw_line(c, 66, 2, 69, 5);
    canvas_draw_line(c, 66, 8, 69, 5);
    canvas_set_color(c, ColorBlack);
    for(unsigned i = 0; i < 4; i++) {
        unsigned n = (m->hub / 4) * 4 + i;
        int y = 21 + 11 * i;
        row(c, y, m->hub == n, titles[n]);
        if(m->hub == n) canvas_set_color(c, ColorWhite);
        if(n == MenuMail && s->unread) envelope(c, 111, y - 7);
        if(n == MenuScenes) heart(c, 114, y - 6);
        if(n == MenuAlbum || n == MenuBadges) {
            char num[12];
            snprintf(
                num, sizeof(num), "%u/10", n == MenuAlbum ? souvenirs(s) : total_bits(s->badges));
            end_label(c, y, num);
        }
        canvas_set_color(c, ColorBlack);
    }
    if(m->toast)
        middle(c, 64, notice_line(m));
    else
        middle(
            c,
            64,
            m->hub < 4 ? TR("< 1/2   OK ВЫБОР >", "< 1/2   OK OPEN >") :
                         TR("< 2/2   OK ВЫБОР >", "< 2/2   OK OPEN >"));
}
static void draw_letter(Canvas* c, Model* m) {
    const Episode* e = &episodes[m->episode - 1];
    unsigned i = m->choice;
    if(m->page == Letter) {
        strip(
            c,
            0,
            name(m, 3 - m->role),
            m->incoming ? TR("ПИШЕТ", "SAYS") : TR("НАЕДИНЕ", "JUST US"));
        const char* intro = m->episode == Echo ? TX(album[personal(m)->recalled][2]) :
                                                 TX(e->opening[m->role - 1]);
        two_lines(c, 20, intro);
        char who[32];
        snprintf(who, sizeof(who), "%s %s", TR("ВЫ", "YOU"), name(m, m->role));
        strip(c, 32, who, i ? "^ 2/2 v" : "^ 1/2 v");
        two_lines(c, 52, TX(e->choice[i]));
    } else {
        strip(c, 0, name(m, m->role), TR("ВЫ", "YOU"));
        two_lines(c, 20, TX(e->choice[i]));
        strip(c, 32, name(m, 3 - m->role), TR("ОТВЕТ", "REPLY"));
        two_lines(c, 52, TX(e->reply[i]));
    }
}
static unsigned threshold(unsigned i) {
    static const uint8_t marks[] = {0, 20, 40, 60, 80, 95};
    return marks[i];
}
static void draw_journal(Canvas* c, Model* m) {
    Story* s = personal(m);
    if(!s->entries) {
        strip(c, 0, TR("ДНЕВНИК", "JOURNAL"), name(m, 3 - m->role));
        middle(c, 35, TR("ЗДЕСЬ ПОКА ПУСТО", "NO ENTRIES YET"));
        return;
    }
    Memory e = s->journal[m->cursor];
    char date[18];
    short_date(date, sizeof(date), e.at, true);
    strip(c, 0, name(m, 3 - m->role), date);
    if(e.kind >= Started && e.kind <= Missed) {
        middle(c, 27, goal_name(m, e.option + 1));
        middle(
            c,
            43,
            e.kind == Started   ? TR("СЛОВО ДАНО", "PROMISED") :
            e.kind == Fulfilled ? TR("ВЫПОЛНЕНО", "KEPT") :
                                  TR("СРОК ИСТЕК", "MISSED"));
    } else {
        const char* title = e.kind >= OldAction ? TX(actions[e.kind - OldAction]) :
                            e.kind < SceneBase  ? TX(actions[e.kind]) :
                                                  TX(episodes[e.kind - SceneBase - 1].title);
        middle(c, 27, title);
        if(e.kind >= OldAction)
            middle(c, 43, TR("ИЗ ВЕРСИИ 0.4", "FROM VERSION 0.4"));
        else
            middle(c, 43, TR("OK ПЕРЕЧИТАТЬ", "OK READ AGAIN"));
    }
    page_no(c, m->cursor, s->entries);
}
static void draw_local(Canvas* c, Model* m) {
    Story* s = personal(m);
    unsigned i = m->cursor;
    unsigned lv = stage(current_profile(m));
    if(m->page == Hub) {
        draw_hub(c, m);
        return;
    }
    if(m->page == Letter || m->page == LetterReply) {
        draw_letter(c, m);
        return;
    }
    if(m->page == Playback) {
        Memory e = m->replay;
        m->choice = e.option;
        if(e.kind > SceneBase) {
            m->episode = e.kind - SceneBase;
            draw_letter(c, m);
        } else {
            m->selected = e.kind;
            m->result = e.outcome;
            m->topic = e.kind == Chat ? e.variant : 0;
            m->variant = e.kind == Chat ? 0 : e.variant;
            draw_conversation(c, m);
        }
        return;
    }
    if(m->page == Journal) {
        draw_journal(c, m);
        return;
    }
    if(m->page == Notice) {
        strip(c, 0, name(m, 3 - m->role), "OK");
        middle(c, 35, notice_line(m));
        return;
    }
    if(m->page == Mail) {
        strip(c, 0, TR("ПИСЬМА", "INBOX"), name(m, 3 - m->role));
        if(s->unread) {
            middle(c, 25, TX(episodes[s->unread - 1].title));
            middle(
                c,
                42,
                buddy(m)->sleep_until ? TR("ПОСЛЕ СНА", "AFTER SLEEP") :
                                        TR("OK ПРОЧЕСТЬ", "OK READ"));
        } else {
            middle(c, 26, TR("НОВЫХ ПИСЕМ НЕТ", "NO NEW MAIL"));
            middle(c, 41, TR("МНЕ НРАВИТСЯ", "I LIKE"));
            middle(c, 57, TX(actions[favorite(s, m->role)]));
        }
        return;
    }
    if(m->page == Pledge || m->page == PromiseReview) {
        strip(c, 0, TR("ОБЕЩАНИЕ", "PROMISE"), name(m, 3 - m->role));
        if(s->goal) {
            char desc[36], time[16];
            remaining(m, time, sizeof(time));
            snprintf(desc, sizeof(desc), "%s %s", TR("ОСТАЛОСЬ", "TIME LEFT"), time);
            middle(c, 26, goal_name(m, s->goal));
            middle(c, 41, desc);
            middle(c, 61, TR("OK ВЫПОЛНИТЬ", "OK DO IT"));
        } else if(m->page == PromiseReview) {
            middle(c, 24, goal_name(m, i + 1));
            middle(c, 39, TR("СРОК 3 Ч. СРЫВ -2", "3H LIMIT. MISS -2"));
            middle(c, 60, TR("OK ДА   НАЗАД НЕТ", "OK YES   BACK NO"));
        } else {
            for(unsigned k = 0; k < 3; ++k)
                row(c, 23 + 12 * k, i == k, goal_name(m, k + 1));
            middle(c, 62, TR("OK УСЛОВИЯ", "OK REVIEW"));
        }
        return;
    }
    if(m->page == Scenes || m->page == AfterDark) {
        bool night = m->page == AfterDark;
        unsigned id = (night ? LateTalk : LevelFirst) + i;
        unsigned minimum = night ? (i ? 60 : 0) : threshold(i);
        char text[32];
        snprintf(text, sizeof(text), "%u/100", closeness(current_profile(m)));
        strip(c, 0, night ? TR("НОЧЬ", "NIGHT") : TR("НАЕДИНЕ", "JUST US"), text);
        middle(c, 25, TX(episodes[id - 1].title));
        if((night ? i * 3 : i) > lv) {
            snprintf(text, sizeof(text), "%s %u", TR("БЛИЗОСТЬ ОТ", "BOND NEEDED"), minimum);
            middle(c, 42, text);
        } else if(night && !evening(m->now))
            middle(c, 42, "20:00 - 06:00");
        else
            middle(c, 42, TR("OK НАЧАТЬ", "OK START"));
        page_no(c, i, night ? 2 : 6);
        return;
    }
    bool book = m->page == Album;
    bool won = book ? s->souvenirs[i] != 0 : (s->badges & BIT_AT(i)) != 0;
    char tag[16];
    if(won && book)
        short_date(tag, sizeof(tag), s->souvenirs[i], false);
    else
        snprintf(tag, sizeof(tag), "%s", won ? TR("ЕСТЬ", "WON") : TR("ЗАКРЫТО", "LOCKED"));
    strip(c, 0, book ? TR("АЛЬБОМ", "ALBUM") : TR("НАГРАДЫ", "BADGES"), tag);
    middle(c, 23, book ? TX(album[i][0]) : TX(awards[i][0]));
    if(won && book && m->show_detail)
        two_lines(c, 36, TX(album[i][2]));
    else
        two_lines(c, 36, book ? TX(album[i][1]) : TX(awards[i][1]));
    if(won) {
        if(book) {
            heart(c, 5, 56);
            end_label(c, 62, "OK");
        } else
            star(c, 12, 58, 4);
    }
    page_no(c, i, 10);
}

static unsigned cycle_index(unsigned current, unsigned count, bool reverse) {
    return count ? (current + (reverse ? count - 1 : 1)) % count : 0;
}
static void go_local(Model* m, unsigned page) {
    m->cursor = 0;
    m->choice = 0;
    m->show_detail = false;
    m->page = (uint8_t)page;
}
static void notice(Model* m, unsigned message) {
    m->previous_page = m->page;
    m->toast = (uint8_t)message;
    m->page = Notice;
}
static void rewards(Model* m, unsigned before, unsigned items, bool promise, bool hurt) {
    Story* s = personal(m);
    if(promise && !s->goal)
        m->toast = PromiseDone;
    else if(hurt && !s->grudge)
        m->toast = HealedNotice;
    else if(before != s->badges)
        m->toast = NewBadge;
    else if(items < souvenirs(s))
        m->toast = NewItem;
    else
        m->toast = NoticeNone;
}
static void finish_action(Model* m) {
    Story* s = personal(m);
    unsigned flags = s->badges, items = souvenirs(s);
    bool pledged = s->goal != 0, hurt = s->grudge != 0;
    if(m->selected == Night && pledged && evening(m->now)) {
        m->page = List;
        notice(m, NoSleepNotice);
        return;
    }
    uint8_t* v = &m->variants[m->frame.mode == 'D'][m->role][m->selected];
    m->variant = m->selected == Chat ? m->topic : *v;
    m->result = (uint8_t)local_action(
        current_profile(m), m->role, m->selected, m->choice, m->variant, m->now);
    if(m->result < TooSoon) *v = (*v + 1) % 3;
    if(m->frame.mode != 'D') m->dirty = true;
    rewards(m, flags, items, pledged, hurt);
    m->alert = true;
    m->page = Answer;
}
static void begin_action(Model* m, unsigned action) {
    m->selected = (uint8_t)action;
    m->choice = 0;
    m->topic = action == Chat ? (uint8_t)chat_topic(current_profile(m), m->role, m->now) : 0;
    m->page = Prompt;
    if((action == Wish || action == Chat || action == Dare) && !buddy(m)->sleep_until) return;
    finish_action(m);
}
static void begin_letter(Model* m, unsigned id, bool incoming) {
    if(!available(current_profile(m), m->role, id, incoming, m->now)) {
        notice(
            m,
            buddy(m)->sleep_until                    ? SleepNotice :
            m->page == AfterDark && !evening(m->now) ? DarkNotice :
                                                       LockedNotice);
        return;
    }
    m->episode = (uint8_t)id;
    m->origin = m->page;
    m->choice = 0;
    m->incoming = incoming;
    m->page = Letter;
}
static void local_key(Model* m, InputKey key) {
    bool back = key == InputKeyBack, ok = key == InputKeyOk;
    bool reverse = key == InputKeyLeft || key == InputKeyUp;
    bool move = reverse || key == InputKeyRight || key == InputKeyDown;
    Profile* p = current_profile(m);
    Story* s = personal(m);
    if(m->page == Notice) {
        if(ok || back) {
            m->page = m->previous_page;
            m->toast = 0;
        }
        return;
    }
    if(m->page == LetterReply) {
        if(ok || back) {
            if(m->toast) m->toast_at = furi_get_tick();
            go_local(m, Hub);
        }
        return;
    }
    m->toast = 0;
    if(m->page == Hub) {
        if(back) m->page = Home;
        if(key == InputKeyLeft || key == InputKeyRight) m->hub = (m->hub + 4) % 8;
        if(key == InputKeyUp || key == InputKeyDown)
            m->hub = (uint8_t)cycle_index(m->hub, 8, reverse);
        if(ok) {
            const uint8_t destinations[] = {
                List, Mail, Pledge, Scenes, AfterDark, Album, Badges, Journal};
            go_local(m, destinations[m->hub]);
            if(m->page == Mail && s->unread && !buddy(m)->sleep_until)
                begin_letter(m, s->unread, true);
            if(m->page == Scenes) m->cursor = (uint8_t)stage(p);
            if(m->page == AfterDark && stage(p) >= 3) m->cursor = s->nights_done == 1 ? 1 : 0;
        }
    } else if(m->page == Playback) {
        if(ok || back) m->page = Journal;
    } else if(m->page == Letter) {
        if(back) {
            m->page = m->origin;
            return;
        }
        if(move) m->choice ^= 1;
        if(ok) {
            unsigned before = s->badges, items = souvenirs(s);
            bool promised = s->goal != 0, hurt = s->grudge != 0;
            if(!answer_letter(p, m->role, m->episode, m->choice, m->incoming, m->now)) {
                m->page = Hub;
                notice(m, StaleNotice);
                return;
            }
            rewards(m, before, items, promised, hurt);
            if(!promised && s->goal) m->toast = PromiseNotice;
            if(m->frame.mode != 'D') m->dirty = true;
            m->page = LetterReply;
            m->alert = true;
        }
    } else if(m->page == PromiseReview) {
        if(back) m->page = Pledge;
        if(ok) {
            m->page = Pledge;
            if(make_promise(p, m->role, m->cursor + 1, m->now)) {
                if(m->frame.mode != 'D') m->dirty = true;
                m->alert = true;
            } else
                notice(m, SleepNotice);
        }
    } else if(back)
        go_local(m, Hub);
    else if(m->page == Mail) {
        if(ok && s->unread) begin_letter(m, s->unread, true);
    } else if(m->page == Pledge) {
        if(!s->goal && move) m->cursor = (uint8_t)cycle_index(m->cursor, 3, reverse);
        if(ok) {
            if(s->goal)
                begin_action(m, goal_action(s->goal));
            else if(buddy(m)->sleep_until)
                notice(m, SleepNotice);
            else
                m->page = PromiseReview;
        }
    } else if(m->page == Journal) {
        if(move) m->cursor = (uint8_t)cycle_index(m->cursor, s->entries, reverse);
        if(ok && s->entries) {
            Memory e = s->journal[m->cursor];
            if(e.kind < Started) {
                m->replay = e;
                m->page = Playback;
            }
        }
    } else if(m->page == Scenes || m->page == AfterDark) {
        bool night = m->page == AfterDark;
        if(move) m->cursor = (uint8_t)cycle_index(m->cursor, night ? 2 : 6, reverse);
        if(ok) begin_letter(m, (night ? LateTalk : LevelFirst) + m->cursor, false);
    } else {
        if(move) {
            m->cursor = (uint8_t)cycle_index(
                m->cursor, m->page == Album ? KeepsakeCount : BadgeCount, reverse);
            m->show_detail = false;
        }
        if(ok && m->page == Album) m->show_detail = !m->show_detail;
    }
}
