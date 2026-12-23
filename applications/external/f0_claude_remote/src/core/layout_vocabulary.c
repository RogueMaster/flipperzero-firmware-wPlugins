#include "layout_vocabulary.h"

#include <string.h>

typedef struct {
    LayoutMark mark;
    const char* name;
} LayoutVocabularyMark;

static const char* const layout_vocabulary_voice_name = "voice";
static const char* const layout_vocabulary_next_layout_name = "next layout";

static const char* const layout_vocabulary_button_names[KeymapKeyMAX] = {
    [KeymapKeyUp] = "Up",
    [KeymapKeyDown] = "Down",
    [KeymapKeyLeft] = "Left",
    [KeymapKeyRight] = "Right",
    [KeymapKeyOk] = "OK",
};

static const char* const layout_vocabulary_gesture_names[LayoutGestureMAX] = {
    [LayoutGestureTap] = "tap",
    [LayoutGestureHold] = "hold",
};

/* Claude Code keeps Ctrl+C, D, H, I and M, and a terminal takes A, B and Z: those have no row. */
static const char* const layout_vocabulary_key_names[TransportKeyMAX] = {
    [TransportKeyArrowDown] = "down",
    [TransportKeyArrowLeft] = "left",
    [TransportKeyArrowRight] = "right",
    [TransportKeyArrowUp] = "up",
    [TransportKeyBackspace] = "backspace",
    [TransportKeyControlE] = "ctrl+e",
    [TransportKeyControlF] = "ctrl+f",
    [TransportKeyControlG] = "ctrl+g",
    [TransportKeyControlJ] = "ctrl+j",
    [TransportKeyControlK] = "ctrl+k",
    [TransportKeyControlL] = "ctrl+l",
    [TransportKeyControlN] = "ctrl+n",
    [TransportKeyControlO] = "ctrl+o",
    [TransportKeyControlP] = "ctrl+p",
    [TransportKeyControlQ] = "ctrl+q",
    [TransportKeyControlR] = "ctrl+r",
    [TransportKeyControlS] = "ctrl+s",
    [TransportKeyControlT] = "ctrl+t",
    [TransportKeyControlU] = "ctrl+u",
    [TransportKeyControlV] = "ctrl+v",
    [TransportKeyControlW] = "ctrl+w",
    [TransportKeyControlX] = "ctrl+x",
    [TransportKeyControlY] = "ctrl+y",
    [TransportKeyDelete] = "delete",
    [TransportKeyEnd] = "end",
    [TransportKeyEnter] = "enter",
    [TransportKeyEsc] = "esc",
    [TransportKeyHome] = "home",
    [TransportKeyPageDown] = "pagedown",
    [TransportKeyPageUp] = "pageup",
    [TransportKeySpace] = "space",
    [TransportKeyTab] = "tab",
};

/* LayoutMark has no …MAX, as a switch is over it, so the marks are pairs. */
static const LayoutVocabularyMark layout_vocabulary_marks[] = {
    {LayoutMarkArrowUp, "Up"},
    {LayoutMarkArrowDown, "Down"},
    {LayoutMarkArrowLeft, "Left"},
    {LayoutMarkArrowRight, "Right"},
    {LayoutMarkPageUp, "PageUp"},
    {LayoutMarkPageDown, "PageDown"},
    {LayoutMarkEnter, "Enter"},
    {LayoutMarkCommand, "Command"},
    {LayoutMarkVoice, "Voice"},
};

static const size_t layout_vocabulary_mark_count =
    sizeof(layout_vocabulary_marks) / sizeof(layout_vocabulary_marks[0]);

/* <ctype.h> is undefined for a negative char, which a byte above 0x7F is where char is signed. */
static bool layout_vocabulary_is_printable(char c) {
    return c >= ' ' && c <= '~';
}

static char layout_vocabulary_fold(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

static bool layout_vocabulary_names(const char* value, size_t length, const char* name) {
    if(name == NULL || strlen(name) != length) {
        return false;
    }

    for(size_t i = 0; i < length; i++) {
        if(layout_vocabulary_fold(value[i]) != layout_vocabulary_fold(name[i])) {
            return false;
        }
    }

    return true;
}

static bool layout_vocabulary_key(const char* name, size_t length, TransportKey* key) {
    for(TransportKey candidate = 0; candidate < TransportKeyMAX; candidate++) {
        if(layout_vocabulary_names(name, length, layout_vocabulary_key_names[candidate])) {
            *key = candidate;

            return true;
        }
    }

    return false;
}

bool layout_vocabulary_button(const char* value, KeymapKey* button) {
    for(KeymapKey candidate = 0; candidate < KeymapKeyMAX; candidate++) {
        if(layout_vocabulary_names(
               value, strlen(value), layout_vocabulary_button_names[candidate])) {
            *button = candidate;

            return true;
        }
    }

    return false;
}

bool layout_vocabulary_gesture(const char* value, LayoutGesture* gesture) {
    for(LayoutGesture candidate = 0; candidate < LayoutGestureMAX; candidate++) {
        if(layout_vocabulary_names(
               value, strlen(value), layout_vocabulary_gesture_names[candidate])) {
            *gesture = candidate;

            return true;
        }
    }

    return false;
}

bool layout_vocabulary_voice(const char* value) {
    return layout_vocabulary_names(value, strlen(value), layout_vocabulary_voice_name);
}

bool layout_vocabulary_next_layout(const char* value) {
    return layout_vocabulary_names(value, strlen(value), layout_vocabulary_next_layout_name);
}

bool layout_vocabulary_keys(const char* value, TransportKey* keys, size_t room, size_t* count) {
    size_t written = 0;
    const char* name = value;

    while(true) {
        size_t length = strcspn(name, " ");

        if(written == room || !layout_vocabulary_key(name, length, &keys[written])) {
            return false;
        }

        written++;

        if(name[length] == '\0') {
            break;
        }

        name += length + 1;
    }

    *count = written;

    return true;
}

bool layout_vocabulary_mark(const char* value, LayoutMark* mark) {
    for(size_t i = 0; i < layout_vocabulary_mark_count; i++) {
        if(layout_vocabulary_names(value, strlen(value), layout_vocabulary_marks[i].name)) {
            *mark = layout_vocabulary_marks[i].mark;

            return true;
        }
    }

    return false;
}

bool layout_vocabulary_text(const char* value) {
    if(value[0] == '\0') {
        return false;
    }

    for(const char* c = value; *c != '\0'; c++) {
        if(!layout_vocabulary_is_printable(*c)) {
            return false;
        }
    }

    return true;
}
