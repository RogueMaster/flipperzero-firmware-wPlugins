#include "board_info.h"
#include "protocol.h"
#include <string.h>

bool fw_board_info_request(FwBoardInfo* i, uint32_t now, bool available,
                           bool (*send)(void*, const char*), void* context) {
    if(i->pending)
        return false;
    *i = (FwBoardInfo){.state = FwInfoBusy};
    if(!available || !send)
        return false;
    i->state = FwInfoWaiting;
    i->pending = true;
    i->requested_at = now;
    if(send(context, "version"))
        return true;
    *i = (FwBoardInfo){.state = FwInfoBusy};
    return false;
}
static bool token(const char* s) {
    if(!*s)
        return false;
    for(; *s; ++s)
        if(!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
             *s == '.' || *s == '_' || *s == '+' || *s == '-'))
            return false;
    return true;
}
static bool hex(const char* s, unsigned min, unsigned max) {
    size_t n = strlen(s);
    if(n < min || n > max)
        return false;
    for(; *s; ++s)
        if(!((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f')))
            return false;
    return true;
}
static bool utc(const char* s) {
    if(!strcmp(s, "unknown"))
        return true;
    if(strlen(s) != 16 || s[8] != 'T' || s[15] != 'Z')
        return false;
    for(unsigned j = 0; j < 15; ++j)
        if(j != 8 && (s[j] < '0' || s[j] > '9'))
            return false;
    return true;
}
void fw_board_info_line(FwBoardInfo* i, const char* line) {
    if(!strncmp(line, "ready:", 6)) {
        *i = (FwBoardInfo){0};
        return;
    }
    if(i->pending && !strncmp(line, "error: unknown command", 22)) {
        i->valid = false;
        i->state = FwInfoUnsupported;
        return;
    }
    if(strncmp(line, "VERSION ", 8))
        return;
    FwBoardInfo next = {.state = FwInfoReady,
                        .valid = true,
                        .pending = i->pending,
                        .requested_at = i->requested_at};
    char schema[3], app[16];
#define FIELD(name, dest) fw_field(line, name, dest, sizeof(dest))
    bool valid = FIELD("schema", schema) && !strcmp(schema, "1") && FIELD("app", app) &&
                 !strcmp(app, "fz-wifi") && FIELD("version", next.version) && token(next.version) &&
                 FIELD("git", next.git) &&
                 (!strcmp(next.git, "unknown") || hex(next.git, 12, 40)) &&
                 FIELD("state", next.source) &&
                 (!strcmp(next.source, "clean") || !strcmp(next.source, "dirty") ||
                  !strcmp(next.source, "unknown")) &&
                 FIELD("profile", next.profile) &&
                 (!strcmp(next.profile, "wifi") || !strcmp(next.profile, "wifi_legacy")) &&
                 FIELD("idf", next.idf) && token(next.idf) && FIELD("built", next.built) &&
                 utc(next.built) && FIELD("elf", next.elf) && hex(next.elf, 16, 16);
#undef FIELD
    if(valid)
        *i = next;
    else {
        i->valid = false;
        i->state = FwInfoInvalid;
    }
}
void fw_board_info_prompt(FwBoardInfo* i) {
    if(!i->pending)
        return;
    i->pending = false;
    if(!i->valid && i->state == FwInfoWaiting)
        i->state = FwInfoUnsupported;
}
void fw_board_info_tick(FwBoardInfo* i, uint32_t now) {
    if(i->pending && now - i->requested_at >= 2000u) {
        i->pending = i->valid = false;
        i->state = FwInfoTimeout;
    }
}
