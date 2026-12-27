#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>

#define TOPICS 20
enum {
    KeptChat = TOPICS,
    MissedChat,
    ReturnChat,
    BoldChat,
    AllTopics
};

// The index is the speaking hero: 1 -> Lucia, 2 -> Jason. Preserve v1's mapping.
typedef struct {
    struct {
        uint8_t mood, bond;
    } buddy[3];
    uint8_t mute, last_hero;
} Legacy;
enum {
    Mood,
    Trust,
    Love,
    Spark,
    Play,
    Energy,
    StatCount
};
enum {
    Flirt,
    Kiss,
    Joke,
    Dare,
    Wish,
    Chat,
    Care,
    Night,
    ActionCount
};
enum {
    Warm,
    Bold,
    Cool,
    Refused,
    Repeated,
    TooSoon,
    Daytime,
    Resting,
    OutcomeCount
};
typedef struct {
    uint32_t last, sleep_until;
    uint8_t stat[StatCount];
    uint8_t last_action, repeats, topic, outcome;
    uint8_t history[4], count, wish;
} Buddy;
// Keep the entire v2 prefix byte-for-byte, including the two trailing padding bytes.
enum {
    LetterNone,
    Hello,
    MissYou,
    Echo,
    Hurt,
    Jealous,
    AskChat,
    AskCare,
    AskKiss,
    LateTalk,
    NightRide,
    SeaGlass,
    DriveIn,
    Lighthouse,
    Gratitude,
    LevelFirst,
    LevelLast = LevelFirst + 5,
    LetterCount
};
enum {
    Note,
    TokenKiss,
    Photo,
    Shell,
    Ticket,
    Beacon,
    Moon,
    Ribbon,
    SpareKey,
    Locket,
    KeepsakeCount
};
enum {
    FirstReply,
    KeptWord,
    Peacemaker,
    NightOwl,
    Collector,
    AllActions,
    Soulmates,
    Listener,
    ThreeDates,
    CloseFriends,
    BadgeCount
};
enum {
    MemoryCount = 12,
    SceneBase = 8,
    Started = 48,
    Fulfilled,
    Missed,
    OldAction = 64
};
enum {
    NoGoal,
    GoalChat,
    GoalCare,
    GoalKiss,
    GoalCount
};
typedef struct {
    uint32_t at;
    uint8_t kind, option, outcome, variant;
} Memory;
typedef struct {
    uint32_t next, deadline, checked, last_rare, contact;
    uint32_t souvenirs[KeepsakeCount];
    Memory journal[MemoryCount];
    uint16_t badges;
    uint8_t liked[ActionCount];
    uint8_t unread, grudge, goal, entries, cycle, nights, rare, invitations;
    uint8_t kept, received, nights_done, scenes, previous, remembered, recalled;
} Story;
typedef struct {
    uint32_t revision, token, updated, day;
    int16_t pending; // signed half points, shared by both partners
    uint8_t gained, lost, mute, last_hero;
    Buddy buddy[3];
    Story stories[2];
} Profile;
#define V2_BYTES offsetof(Profile, stories)
static Story* story(Profile* p, unsigned hero) {
    return &p->stories[hero - 1];
}

static uint8_t bounded(int n) {
    return (uint8_t)(n < 0 ? 0 : n > 100 ? 100 : n);
}
static Profile initial_profile(uint32_t now, uint32_t token, const Legacy* old) {
    Profile p = {0};
    p.token = token ? token : 1;
    p.updated = now;
    p.day = now / 86400;
    p.last_hero = old && old->last_hero == 2 ? 2 : 1;
    p.mute = old && old->mute == 1;
    for(unsigned i = 1; i <= 2; ++i) {
        Buddy* b = &p.buddy[i];
        b->stat[Mood] = old && old->buddy[i].mood <= 100 ? old->buddy[i].mood : i == 1 ? 72 : 68;
        b->stat[Trust] = old && old->buddy[i].bond <= 100 ? old->buddy[i].bond : i == 1 ? 55 : 58;
        b->stat[Love] = 50;
        b->stat[Spark] = i == 1 ? 60 : 48;
        b->stat[Play] = i == 1 ? 68 : 54;
        b->stat[Energy] = 85;
        b->wish = i == 1 ? Joke : Care;
        b->last_action = ActionCount;
    }
    return p;
}
static bool valid_profile(const Profile* p) {
    if(!p->token || p->last_hero < 1 || p->last_hero > 2 || p->mute > 1 || p->pending < -400 ||
       p->pending > 400 || p->gained > 12 || p->lost > 6)
        return false;
    for(unsigned i = 1; i <= 2; ++i) {
        const Buddy* b = &p->buddy[i];
        const Story* st = &p->stories[i - 1];
        if(st->unread >= LetterCount || st->grudge > 2 || st->goal >= GoalCount ||
           st->entries > MemoryCount || st->remembered >= KeepsakeCount ||
           st->recalled >= KeepsakeCount || st->previous >= LetterCount ||
           (!st->goal != !st->deadline))
            return false;
        for(unsigned j = 0; j < st->entries; j++) {
            const Memory* e = &st->journal[j];
            if(e->option > 2 || e->outcome >= OutcomeCount ||
               (e->kind == Chat ? e->variant >= AllTopics : e->variant > 2))
                return false;
            if(e->kind < SceneBase) continue;
            if(e->kind > SceneBase && e->kind < SceneBase + LetterCount && e->option < 2) continue;
            if(e->kind >= Started && e->kind <= Missed) continue;
            if(e->kind < OldAction || e->kind >= OldAction + ActionCount) return false;
        }
        if(b->wish >= ActionCount || b->last_action > ActionCount || b->count > 4 ||
           b->topic >= TOPICS || b->outcome >= OutcomeCount)
            return false;
        for(unsigned j = 0; j < StatCount; ++j)
            if(b->stat[j] > 100) return false;
        for(unsigned j = 0; j < b->count; ++j)
            if(b->history[j] >= ActionCount) return false;
    }
    return true;
}
static unsigned closeness(const Profile* p) {
    unsigned level = 0;
    for(int i = 1; i <= 2; ++i)
        level += p->buddy[i].stat[Love] + p->buddy[i].stat[Trust];
    return level / 4;
}
static bool evening(uint32_t now) {
    return now % 86400 >= 20 * 3600 || now % 86400 < 6 * 3600;
}
static void advance_time(Profile* p, uint32_t now) {
    if(now < p->updated) p->updated = now;
    if(now / 86400 > p->day) {
        p->day = now / 86400;
        p->gained = p->lost = 0;
    }
    unsigned hours = (now - p->updated) / 3600;
    p->updated += hours * 3600;
    if(hours > 24) hours = 24;
    for(int i = 1; i <= 2; ++i) {
        Buddy* b = &p->buddy[i];
        if(now < b->last) {
            b->last = 0;
            b->sleep_until = 0;
        }
        if(b->sleep_until && now >= b->sleep_until) {
            b->sleep_until = 0;
            b->stat[Energy] = 100;
        }
        if(!hours) continue;
        b->stat[Energy] = bounded(b->stat[Energy] + (int)hours * 6);
        uint32_t contact = p->stories[i - 1].contact;
        if(contact < b->last) contact = b->last;
        if(contact && now > contact && now - contact > 12 * 3600 && b->stat[Mood] > 40) {
            int after = b->stat[Mood] - (int)hours;
            b->stat[Mood] = after < 40 ? 40 : (uint8_t)after;
        }
    }
}
static void award(Profile* p, int delta) {
    if(delta > 12 - p->gained) delta = 12 - p->gained;
    if(delta < p->lost - 6) delta = p->lost - 6;
    if(delta > 400 - p->pending) delta = 400 - p->pending;
    if(delta < -400 - p->pending) delta = -400 - p->pending;
    if(delta > 0)
        p->gained = (uint8_t)(p->gained + delta);
    else
        p->lost = (uint8_t)(p->lost - delta);
    p->pending = (int16_t)(p->pending + delta);
}
// A receipt only consumes the confirmed batch. Later interactions stay queued.
static bool acknowledge(Profile* p, uint32_t token, int amount) {
    int rest = p->pending - amount;
    if(!token || token != p->token || !amount || amount % 2 || amount < -200 || amount > 200 ||
       rest < -400 || rest > 400)
        return false;
    p->pending = (int16_t)rest;
    if(!++p->token) ++p->token;
    return true;
}

static unsigned
    interact(Profile* p, unsigned hero, unsigned action, unsigned choice, uint32_t now) {
    if(hero < 1 || hero > 2 || action >= ActionCount || choice > 2) return Refused;
    advance_time(p, now);
    Buddy* b = &p->buddy[hero];
    if(b->sleep_until) return Resting;
    if(action == Night && !evening(now)) return Daytime;
    if(b->last && now - b->last < 5) return TooSoon;
    bool same = b->last && now - b->last < 1800 && action == b->last_action;
    b->repeats = same ? bounded(b->repeats + 1) : 0;
    uint8_t* v = b->stat;
    bool cheeky = action == Joke || action == Flirt || (action == Dare && choice == 1);
    bool tired = v[Energy] < 18 || v[Mood] < 35;
    unsigned outcome = Warm;
    int points = 1;
    if(cheeky && story(p, hero)->grudge) {
        outcome = Refused;
        points = 0;
    } else if(same && action != Chat && action != Dare) {
        outcome = Repeated;
        points = 0;
        v[Play] = bounded(v[Play] - 2);
    } else if((action == Chat || action == Dare) && choice == 2) {
        outcome = Cool;
        points = -2;
        v[Mood] = bounded(v[Mood] - 5);
        v[Trust] = bounded(v[Trust] - 2);
    } else if(cheeky && (tired || v[Play] < 28 || v[Trust] < 25)) {
        outcome = Refused;
        points = 0;
        v[Mood] = bounded(v[Mood] - 1);
    } else {
        outcome = (cheeky || (action == Chat && choice == 1)) && v[Play] >= 50 &&
                          closeness(p) >= 45 ?
                      Bold :
                      Warm;
        v[Mood] = bounded(v[Mood] + (action == Care && tired ? 10 : 4));
        v[Trust] = bounded(v[Trust] + (action == Wish || action == Care ? 3 : 1));
        v[Love] = bounded(v[Love] + (action == Kiss || action == Night ? 3 : 1));
        v[Play] = bounded(v[Play] + (action == Dare || action == Joke ? 5 : 1));
        v[Spark] = bounded(v[Spark] + (cheeky || action == Kiss ? 4 : 1));
        v[Energy] = bounded(v[Energy] + (action == Care ? 12 : cheeky ? -8 : -3));
        if(action == Wish) {
            if(b->wish == Joke || b->wish == Dare)
                v[Play] = bounded(v[Play] + 4);
            else if(b->wish == Kiss || b->wish == Flirt)
                v[Spark] = bounded(v[Spark] + 4);
            else if(b->wish == Care)
                v[Energy] = bounded(v[Energy] + 8);
            points = 4;
            b->wish = (b->wish + 1) % 4;
        } else if(action == Care)
            points = 2;
        if(action == Night) b->sleep_until = now + 3600 * 6;
    }
    if(action == Chat) b->topic = (b->topic + 1) % TOPICS;
    b->last = now;
    b->last_action = (uint8_t)action;
    b->outcome = (uint8_t)outcome;
    memmove(b->history + 1, b->history, 3);
    b->history[0] = (uint8_t)action;
    if(b->count < 4) ++b->count;
    award(p, same && points > 0 ? 0 : points);
    return outcome;
}
