#pragma once
#include "buddy.h"

#define PROMISE_TIME (3u * 3600u)
#define BIT_AT(i)    (1u << (i))

static uint32_t later(uint32_t now, uint32_t delay) {
    return delay > UINT32_MAX - now ? UINT32_MAX : now + delay;
}
static unsigned stage(const Profile* p) {
    unsigned v = closeness(p);
    return v < 20 ? 0 : v < 40 ? 1 : v < 60 ? 2 : v < 80 ? 3 : v < 95 ? 4 : 5;
}
static unsigned total_bits(unsigned flags) {
    unsigned n = 0;
    for(; flags; flags &= flags - 1)
        ++n;
    return n;
}
static unsigned souvenirs(const Story* s) {
    unsigned n = 0;
    for(unsigned i = 0; i < KeepsakeCount; i++)
        if(s->souvenirs[i]) ++n;
    return n;
}
static unsigned favorite(const Story* s, unsigned role) {
    unsigned top = role == 1 ? Joke : Care;
    for(unsigned i = 0; i < ActionCount; i++)
        if(s->liked[i] > s->liked[top]) top = i;
    return top;
}
static void remember(
    Story* s,
    uint32_t now,
    unsigned type,
    unsigned option,
    unsigned outcome,
    unsigned variant) {
    memmove(s->journal + 1, s->journal, (MemoryCount - 1) * sizeof(Memory));
    Memory e = {now, (uint8_t)type, (uint8_t)option, (uint8_t)outcome, (uint8_t)variant};
    s->journal[0] = e;
    if(s->entries < MemoryCount) ++s->entries;
}
static void collect(Story* s, unsigned item, uint32_t now) {
    if(!s->souvenirs[item]) s->souvenirs[item] = now ? now : 1;
    s->remembered = (uint8_t)item;
}
static void milestones(Profile* p, unsigned hero, uint32_t now) {
    Story* s = story(p, hero);
    if(s->received) s->badges |= BIT_AT(FirstReply);
    if(s->received >= 5) s->badges |= BIT_AT(Listener);
    if(s->kept) s->badges |= BIT_AT(KeptWord);
    if(s->nights_done == 3) s->badges |= BIT_AT(NightOwl);
    if(s->souvenirs[Shell] && s->souvenirs[Ticket] && s->souvenirs[Beacon])
        s->badges |= BIT_AT(ThreeDates);
    unsigned n = 0;
    for(unsigned i = 0; i < ActionCount; i++)
        if(s->liked[i]) ++n;
    if(n == ActionCount) s->badges |= BIT_AT(AllActions);
    if(stage(p) >= 3) s->badges |= BIT_AT(CloseFriends);
    if(stage(p) >= 5) {
        s->badges |= BIT_AT(Soulmates);
        if(!s->souvenirs[Locket]) collect(s, Locket, now);
    }
    if(souvenirs(s) >= 5) s->badges |= BIT_AT(Collector);
}
static unsigned goal_action(unsigned goal) {
    return goal == GoalCare ? Care : goal == GoalKiss ? Kiss : Chat;
}
static bool make_promise(Profile* p, unsigned hero, unsigned goal, uint32_t now) {
    if(!hero || hero > 2 || !goal || goal >= GoalCount) return false;
    Story* s = story(p, hero);
    if(s->goal || p->buddy[hero].sleep_until > now) return false;
    s->goal = (uint8_t)goal;
    s->deadline = later(now, PROMISE_TIME);
    if(s->unread >= AskChat && s->unread <= AskKiss) s->unread = 0;
    s->next = later(now, 3600);
    remember(s, now, Started, goal - 1, Warm, 0);
    return true;
}
static void reconcile(Story* s, Buddy* b, uint32_t now) {
    if(!s->grudge) return;
    s->grudge = 0;
    if(s->unread == Hurt || s->unread == Jealous) s->unread = 0;
    s->badges |= BIT_AT(Peacemaker);
    b->stat[Trust] = bounded(b->stat[Trust] + 2);
    collect(s, Ribbon, now);
}
static void upset(Story* s, bool jealous, uint32_t now) {
    s->grudge = jealous ? 2 : 1;
    s->unread = jealous ? Jealous : Hurt;
    s->next = later(now, 3600);
}
static void seed_stories(Profile* p, uint32_t now) {
    for(unsigned hero = 1; hero <= 2; hero++) {
        Story* s = story(p, hero);
        Buddy* b = &p->buddy[hero];
        if(s->checked) continue;
        s->checked = now;
        s->contact = b->last;
        s->next = later(now, 15);
        for(unsigned j = b->count; j > 0; j--)
            remember(s, 0, OldAction + b->history[j - 1], 0, Warm, 0);
        if(b->last && now >= b->last && now - b->last >= 4 * 3600u) s->next = now;
        milestones(p, hero, now);
    }
}
// No daemon: evaluate the RTC on open and once per second while running.
// Only one unanswered message per partner. Never build a backlog while closed.
static bool tick_story(Profile* p, unsigned hero, uint32_t now) {
    Story* s = story(p, hero);
    Buddy* b = &p->buddy[hero];
    bool changed = false;
    if(now < s->checked) {
        uint32_t elapsed = s->checked - now;
        if(s->goal)
            s->deadline = later(now, s->deadline > s->checked ? s->deadline - s->checked : 1);
        s->next = s->next > elapsed ? s->next - elapsed : now;
        s->contact = s->contact > elapsed ? s->contact - elapsed : 0;
        s->last_rare = s->last_rare > elapsed ? s->last_rare - elapsed : 0;
        changed = true;
    }
    s->checked = now;
    if(s->goal && now >= s->deadline) {
        remember(s, now, Missed, s->goal - 1, Cool, 0);
        s->goal = 0;
        s->deadline = 0;
        b->stat[Trust] = bounded(b->stat[Trust] - 6);
        b->stat[Mood] = bounded(b->stat[Mood] - 8);
        award(p, -4);
        upset(s, false, now);
        changed = true;
    }
    if(s->unread || b->sleep_until > now || now < s->next) return changed;
    unsigned letter = Hello;
    unsigned level = stage(p);
    bool away = s->contact && now > s->contact && now - s->contact >= 12 * 3600;
    unsigned roll = (now / 3600u + p->token + 13 * hero + 7 * s->cycle) % 7;
    bool date = level >= 3 && !s->goal && b->stat[Mood] >= 45 &&
                (!s->last_rare || (now > s->last_rare && now - s->last_rare >= 20 * 3600u)) &&
                (s->invitations >= 5 || (s->invitations >= 2 && roll == 0));
    if(s->grudge)
        letter = s->grudge == 2 ? Jealous : Hurt;
    else if(!s->cycle && !s->received)
        letter = away ? MissYou : Hello;
    else if(date) {
        letter = SeaGlass + s->rare % 3;
        ++s->rare;
        s->invitations = 0;
        s->last_rare = now;
    } else if(away && s->previous != MissYou)
        letter = MissYou;
    else if(s->kept && s->journal[0].kind == Fulfilled && s->previous != Gratitude)
        letter = Gratitude;
    else if(evening(now) && s->previous != LateTalk && s->previous != NightRide)
        letter = (s->nights++ % 2 && level >= 3) ? NightRide : LateTalk;
    else if(!s->goal && s->cycle % 3 == 1) {
        unsigned liked = favorite(s, hero);
        letter = liked == Care ? AskCare : liked == Kiss || liked == Flirt ? AskKiss : AskChat;
    } else if(s->souvenirs[s->remembered] && s->previous != Echo)
        letter = Echo;
    else
        letter = LevelFirst + level;
    if(letter >= LevelFirst && letter == s->previous) letter = Hello;
    if(letter == Echo) s->recalled = s->remembered;
    s->unread = (uint8_t)letter;
    if(s->invitations < 255) ++s->invitations;
    ++s->cycle;
    s->next = later(now, 3600);
    return true;
}
static bool update_life(Profile* p, uint32_t now) {
    uint32_t previous = p->updated;
    advance_time(p, now);
    bool dirty = previous != p->updated;
    for(unsigned i = 1; i <= 2; i++)
        if(tick_story(p, i, now)) dirty = true;
    return dirty;
}
// Freeze the question on entry. A letter arriving while choosing must not
// change either the answer or the conversation stored in the journal.
static unsigned chat_topic(Profile* p, unsigned hero, uint32_t now) {
    Story* s = story(p, hero);
    unsigned normal = p->buddy[hero].topic;
    if(!s->entries) return normal;
    Memory prev = s->journal[0];
    unsigned topic = normal;
    if(prev.kind == Fulfilled)
        topic = KeptChat;
    else if(prev.kind == Missed)
        topic = MissedChat;
    else if(s->contact && now > s->contact && now - s->contact >= 12 * 3600u)
        topic = ReturnChat;
    else if(
        prev.kind == Chat && prev.option == 1 && prev.variant < TOPICS && now >= prev.at &&
        now - prev.at < 3600u)
        topic = BoldChat;
    for(unsigned i = 0; i < s->entries && i < 6; ++i)
        if(s->journal[i].kind == Chat && s->journal[i].variant == topic) return normal;
    return topic;
}
static unsigned local_action(
    Profile* p,
    unsigned hero,
    unsigned action,
    unsigned choice,
    unsigned variant,
    uint32_t now) {
    if(!hero || hero > 2 || action >= ActionCount || choice > 2) return Refused;
    update_life(p, now);
    Story* s = story(p, hero);
    Buddy* b = &p->buddy[hero];
    unsigned regular = b->topic;
    unsigned topic = action == Chat && variant >= TOPICS && variant < AllTopics ? variant :
                                                                                  regular;
    if(action == Night && s->goal && evening(now)) return Refused;
    unsigned result = interact(p, hero, action, choice, now);
    if(result >= TooSoon) return result;
    if(action == Chat && topic >= TOPICS) b->topic = (uint8_t)regular;
    s->contact = now;
    remember(s, now, action, choice, result, action == Chat ? topic : variant % 3);
    if(result == Cool) {
        // Lucia's bar question and Jason's lipstick question can lead to jealousy.
        bool jealous = action == Chat && ((hero == 1 && topic == 8) || (hero == 2 && topic == 9));
        upset(s, jealous || s->grudge == 1, now);
    }
    if(result > Bold) return result;
    if(s->liked[action] < 255) ++s->liked[action];
    if(s->liked[action] >= 3 && favorite(s, hero) == action)
        b->stat[Mood] = bounded(b->stat[Mood] + 2);
    if(action == Kiss) collect(s, TokenKiss, now);
    if(action == Night) collect(s, Moon, now);
    if(action == Care) reconcile(s, b, now);
    if(s->goal && action == goal_action(s->goal)) {
        remember(s, now, Fulfilled, s->goal - 1, result, 0);
        s->goal = 0;
        s->deadline = 0;
        if(s->kept < 255) ++s->kept;
        collect(s, SpareKey, now);
        b->stat[Trust] = bounded(b->stat[Trust] + 4);
        award(p, 2);
    }
    milestones(p, hero, now);
    return result;
}
static bool available(const Profile* p, unsigned hero, unsigned id, bool incoming, uint32_t now) {
    if(!hero || hero > 2 || !id || id >= LetterCount || p->buddy[hero].sleep_until > now)
        return false;
    const Story* s = &p->stories[hero - 1];
    if(incoming) return s->unread == id;
    if(id == LateTalk || id == NightRide) return evening(now) && (id == LateTalk || stage(p) >= 3);
    return id >= LevelFirst && id <= LevelFirst + stage(p);
}
static bool answer_letter(
    Profile* p,
    unsigned hero,
    unsigned id,
    unsigned choice,
    bool incoming,
    uint32_t now) {
    if(choice > 1 || !available(p, hero, id, incoming, now)) return false;
    Story* s = story(p, hero);
    Buddy* b = &p->buddy[hero];
    bool offer = id >= AskChat && id <= AskKiss;
    if(offer && !choice && !make_promise(p, hero, id - AskChat + 1, now)) return false;
    if(incoming) {
        s->unread = 0;
        if(s->received < 255) ++s->received;
        s->previous = (uint8_t)id;
        s->next = later(now, (90u - stage(p) * 10u) * 60u);
    }
    bool peaceful = id == Hurt || id == Jealous;
    bool positive = !(choice && (offer || peaceful));
    bool first = false;
    if(id >= LevelFirst) {
        unsigned bit = BIT_AT(id - LevelFirst);
        first = !(s->scenes & bit);
        s->scenes |= (uint8_t)bit;
    }
    if(id == NightRide || id == LateTalk) {
        unsigned bit = BIT_AT(id - LateTalk);
        first = !(s->nights_done & bit);
        s->nights_done |= (uint8_t)bit;
        collect(s, Moon, now);
    }
    if(incoming && !s->souvenirs[Note]) collect(s, Note, now);
    if(peaceful && positive) reconcile(s, b, now);
    if(id >= SeaGlass && id <= Lighthouse) collect(s, Shell + id - SeaGlass, now);
    if(id >= LevelFirst + 3) collect(s, Photo, now);
    if(positive && (incoming || first)) {
        b->stat[Love] = bounded(b->stat[Love] + (choice ? 2 : 1));
        b->stat[Mood] = bounded(b->stat[Mood] + 4);
        b->stat[Trust] = bounded(b->stat[Trust] + 1);
        if(!offer) award(p, 1);
    }
    s->contact = now;
    b->outcome = positive ? Warm : Refused;
    remember(s, now, SceneBase + id, choice, b->outcome, 0);
    milestones(p, hero, now);
    return true;
}
