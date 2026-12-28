#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <string.h>
#include <stdio.h>

// Darkness at Home - a tiny text horror adventure.
// Wake in a dark house. Find the brass key and escape before your
// sanity breaks. Optional: restore the lights, find the doll in the
// attic and burn it for the secret ending.

typedef enum {
    ScreenTitle,
    ScreenHelp,
    ScreenRoom,
    ScreenText, // event / result text, OK continues
    ScreenEnding,
} Screen;

typedef enum {
    RoomCellar,
    RoomHall,
    RoomKitchen,
    RoomLibrary,
    RoomBedroom,
    RoomBathroom,
    RoomAttic,
    RoomCount,
} Room;

typedef enum {
    EndNone,
    EndEscape,
    EndMadness,
    EndCaught,
    EndSecret,
} Ending;

#define MAX_CHOICES 6

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    Screen screen;
    bool running;
    // game state
    Room room;
    int battery; // 0..100
    int sanity; // 0..10
    int turns;
    bool has_key;
    bool has_fuse;
    bool fuse_installed;
    bool has_doll;
    bool read_diary;
    bool searched[RoomCount];
    uint8_t key_room; // Library, Bedroom or Bathroom
    uint8_t fuse_room; // Kitchen or Cellar
    uint8_t mirror_looks;
    bool entity_met;
    Ending ending;
    // menu
    char choices[MAX_CHOICES][28];
    uint8_t choice_action[MAX_CHOICES];
    uint8_t choice_count;
    uint8_t sel;
    // text screen
    char text_title[24];
    char text_lines[4][32];
    bool text_to_ending;
} App;

// choice actions
enum {
    ActNone,
    ActGoHall,
    ActGoCellar,
    ActGoKitchen,
    ActGoLibrary,
    ActGoBedroom,
    ActGoBathroom,
    ActGoAttic,
    ActSearch,
    ActFrontDoor,
    ActFuseBox,
    ActReadDiary,
    ActMirror,
    ActBurnDoll,
    ActWait,
};

static const char* ROOM_NAME[RoomCount] =
    {"Cellar", "Hall", "Kitchen", "Library", "Bedroom", "Bathroom", "Attic"};

static const char* ROOM_DESC[RoomCount][2] = {
    {"You wake on cold stone.", "Stairs lead up. A fuse box"},
    {"A long hall. The front", "door is chained shut."},
    {"Rotten food. A black stove", "still smells of ash."},
    {"Dusty shelves. A diary lies", "open on the desk."},
    {"A bed, a wardrobe, and a", "tall mirror facing the wall."},
    {"A cracked tub. The mirror", "is fogged from inside."},
    {"Boxes, cobwebs... and a", "small chair facing you."},
};

static uint32_t rnd(void) {
    return furi_hal_random_get();
}
static uint8_t rnd_below(uint8_t n) {
    return (uint8_t)(rnd() % n);
}

static void
    show_text(App* app, const char* title, const char* l1, const char* l2, const char* l3) {
    snprintf(app->text_title, sizeof(app->text_title), "%s", title);
    snprintf(app->text_lines[0], 32, "%s", l1 ? l1 : "");
    snprintf(app->text_lines[1], 32, "%s", l2 ? l2 : "");
    snprintf(app->text_lines[2], 32, "%s", l3 ? l3 : "");
    app->text_lines[3][0] = '\0';
    app->text_to_ending = false;
    app->screen = ScreenText;
}

static void end_game(App* app, Ending e) {
    app->ending = e;
    app->screen = ScreenEnding;
}

static void new_game(App* app) {
    app->room = RoomCellar;
    app->battery = 70;
    app->sanity = 10;
    app->turns = 0;
    app->has_key = false;
    app->has_fuse = false;
    app->fuse_installed = false;
    app->has_doll = false;
    app->read_diary = false;
    app->mirror_looks = 0;
    app->entity_met = false;
    app->ending = EndNone;
    for(int i = 0; i < RoomCount; i++)
        app->searched[i] = false;
    const uint8_t key_rooms[3] = {RoomLibrary, RoomBedroom, RoomBathroom};
    app->key_room = key_rooms[rnd_below(3)];
    app->fuse_room = rnd_below(2) ? RoomKitchen : RoomCellar;
    app->sel = 0;
    show_text(
        app,
        "You wake up",
        "Head pounding. No phone.",
        "Your flashlight flickers.",
        "Find a way out. Fast.");
}

static void add_choice(App* app, const char* label, uint8_t action) {
    if(app->choice_count >= MAX_CHOICES) return;
    snprintf(app->choices[app->choice_count], 28, "%s", label);
    app->choice_action[app->choice_count] = action;
    app->choice_count++;
}

static void build_choices(App* app) {
    app->choice_count = 0;
    switch(app->room) {
    case RoomCellar:
        if(!app->searched[RoomCellar]) add_choice(app, "Search the crates", ActSearch);
        if(!app->fuse_installed)
            add_choice(app, app->has_fuse ? "Install the fuse" : "Check fuse box", ActFuseBox);
        add_choice(app, "Go up to hall", ActGoHall);
        break;
    case RoomHall:
        add_choice(app, "Kitchen", ActGoKitchen);
        add_choice(app, "Library", ActGoLibrary);
        add_choice(app, "Bedroom", ActGoBedroom);
        add_choice(app, "Bathroom", ActGoBathroom);
        add_choice(app, "Cellar stairs", ActGoCellar);
        add_choice(app, app->has_key ? "Unlock front door" : "Try front door", ActFrontDoor);
        break;
    case RoomKitchen:
        if(!app->searched[RoomKitchen]) add_choice(app, "Search drawers", ActSearch);
        if(app->has_doll) add_choice(app, "Burn doll in stove", ActBurnDoll);
        add_choice(app, "Back to hall", ActGoHall);
        break;
    case RoomLibrary:
        if(!app->searched[RoomLibrary]) add_choice(app, "Search shelves", ActSearch);
        if(!app->read_diary) add_choice(app, "Read the diary", ActReadDiary);
        add_choice(app, "Back to hall", ActGoHall);
        break;
    case RoomBedroom:
        if(!app->searched[RoomBedroom]) add_choice(app, "Search the room", ActSearch);
        add_choice(app, "Look in the mirror", ActMirror);
        if(app->fuse_installed || app->battery > 30) add_choice(app, "Climb to attic", ActGoAttic);
        add_choice(app, "Back to hall", ActGoHall);
        break;
    case RoomBathroom:
        if(!app->searched[RoomBathroom]) add_choice(app, "Search cabinet", ActSearch);
        add_choice(app, "Look in the mirror", ActMirror);
        add_choice(app, "Back to hall", ActGoHall);
        break;
    case RoomAttic:
        if(!app->searched[RoomAttic]) add_choice(app, "Search the boxes", ActSearch);
        add_choice(app, "Climb down", ActGoBedroom);
        break;
    default:
        break;
    }
    if(app->sel >= app->choice_count) app->sel = 0;
}

// returns true if the game ended or a text screen was shown
static bool random_scare(App* app) {
    if(app->fuse_installed) return false; // lights keep it away
    if(app->turns < 6) return false;
    uint8_t roll = rnd_below(100);
    if(roll < 12) {
        app->sanity -= 1;
        if(app->sanity <= 0) {
            end_game(app, EndMadness);
            return true;
        }
        static const char* scares[][3] = {
            {"A whisper:", "\"Stay...\" No one is there.", "Your hands shake."},
            {"Something moved", "in the corner of your eye.", "It is gone now. Probably."},
            {"A child laughs", "somewhere above you.", "The house has no children."},
            {"Cold breath", "on the back of your neck.", "You spin around. Nothing."},
        };
        uint8_t s = rnd_below(4);
        show_text(app, "!", scares[s][0], scares[s][1], scares[s][2]);
        return true;
    }
    if(roll < 17 && !app->entity_met) {
        app->entity_met = true;
        if(app->battery > 25) {
            app->battery -= 25;
            app->sanity -= 2;
            if(app->sanity <= 0) {
                end_game(app, EndMadness);
                return true;
            }
            show_text(
                app,
                "IT IS HERE",
                "A tall shape fills the door.",
                "You burn the light into it.",
                "It recoils. Battery drained.");
        } else {
            end_game(app, EndCaught);
        }
        return true;
    }
    return false;
}

// cost of one action; returns true if game ended / text shown
static bool tick(App* app) {
    app->turns++;
    if(!app->fuse_installed && app->battery > 0) app->battery -= 4;
    if(app->battery < 0) app->battery = 0;
    if(app->battery == 0 && !app->fuse_installed) {
        app->sanity -= 1;
        if(app->sanity <= 0) {
            end_game(app, EndMadness);
            return true;
        }
    }
    return random_scare(app);
}

static void do_search(App* app) {
    Room r = app->room;
    app->searched[r] = true;
    if(r == (Room)app->key_room && !app->has_key) {
        app->has_key = true;
        show_text(
            app, "Found it!", "A heavy brass key.", "It fits the front door.", "Get out. Now.");
        return;
    }
    if(r == (Room)app->fuse_room && !app->has_fuse && !app->fuse_installed) {
        app->has_fuse = true;
        show_text(
            app,
            "Found a fuse",
            "Still good. The fuse box",
            "is down in the cellar.",
            "Lights would help...");
        return;
    }
    switch(r) {
    case RoomAttic:
        if(!app->has_doll) {
            app->has_doll = true;
            app->sanity -= 1;
            show_text(
                app,
                "A doll",
                "Porcelain. Warm to touch.",
                "Its eyes follow you.",
                "Burn it. Burn it now.");
        } else
            show_text(app, "Nothing", "Only dust and dead flies.", "", "");
        break;
    case RoomBathroom:
        app->sanity += 3;
        if(app->sanity > 10) app->sanity = 10;
        show_text(app, "Pills", "You swallow two.", "The whispering fades.", "Sanity restored.");
        break;
    case RoomKitchen:
    case RoomCellar:
        app->battery += 35;
        if(app->battery > 100) app->battery = 100;
        show_text(app, "Batteries!", "Fresh cells for the torch.", "The beam steadies.", "");
        break;
    default:
        show_text(app, "Nothing", "Dust, rot, old paper.", "Nothing useful here.", "");
        break;
    }
    if(app->sanity <= 0) end_game(app, EndMadness);
}

static void do_action(App* app, uint8_t action) {
    // actions that end the game or show their own text first
    switch(action) {
    case ActFrontDoor:
        if(app->has_key) {
            end_game(app, EndEscape);
            return;
        }
        if(tick(app)) return;
        show_text(app, "Locked", "Chains. A brass padlock.", "You need the brass key.", "");
        return;
    case ActBurnDoll:
        end_game(app, EndSecret);
        return;
    case ActMirror:
        app->mirror_looks++;
        if(app->mirror_looks >= 3) {
            end_game(app, EndCaught);
            return;
        }
        if(tick(app)) return;
        if(app->mirror_looks == 1)
            show_text(
                app,
                "Mirror",
                "You look... tired.",
                "Your reflection blinks",
                "a moment too late.");
        else
            show_text(app, "Mirror", "It is smiling now.", "You are not.", "Do not look again.");
        return;
    case ActReadDiary:
        app->read_diary = true;
        app->sanity -= 1;
        if(app->sanity <= 0) {
            end_game(app, EndMadness);
            return;
        }
        if(tick(app)) return;
        show_text(
            app,
            "The diary",
            "\"It lives in the doll.",
            "Burn her in the stove,",
            "or never leave.\" - M.");
        return;
    case ActFuseBox:
        if(app->has_fuse) {
            app->has_fuse = false;
            app->fuse_installed = true;
            show_text(
                app, "Lights!", "The house hums awake.", "The whispering stops.", "For now.");
        } else {
            if(tick(app)) return;
            show_text(app, "Fuse box", "One fuse is missing.", "Find a spare fuse.", "");
        }
        return;
    case ActSearch:
        do_search(app);
        // searching costs time too, but keep the found-item text
        app->turns++;
        if(!app->fuse_installed && app->battery > 0) app->battery -= 4;
        if(app->battery < 0) app->battery = 0;
        return;
    default:
        break;
    }
    // movement
    Room target = app->room;
    switch(action) {
    case ActGoHall:
        target = RoomHall;
        break;
    case ActGoCellar:
        target = RoomCellar;
        break;
    case ActGoKitchen:
        target = RoomKitchen;
        break;
    case ActGoLibrary:
        target = RoomLibrary;
        break;
    case ActGoBedroom:
        target = RoomBedroom;
        break;
    case ActGoBathroom:
        target = RoomBathroom;
        break;
    case ActGoAttic:
        target = RoomAttic;
        break;
    default:
        return;
    }
    app->room = target;
    app->sel = 0;
    if(tick(app)) return;
    app->screen = ScreenRoom;
}

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, title);
    canvas_draw_line(canvas, 0, 13, 127, 13);
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    canvas_clear(canvas);
    char buf[48];
    switch(app->screen) {
    case ScreenTitle:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, "DARKNESS");
        canvas_draw_str_aligned(canvas, 64, 14, AlignCenter, AlignTop, "AT HOME");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignTop, "You wake in the dark.");
        canvas_draw_str_aligned(
            canvas, 64, 40, AlignCenter, AlignTop, "Something is in the house.");
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignTop, "OK: start  Down: help");
        break;
    case ScreenHelp:
        draw_header(canvas, "How to play");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 23, "Find the brass key and");
        canvas_draw_str(canvas, 4, 33, "escape through the front");
        canvas_draw_str(canvas, 4, 43, "door. Watch battery and");
        canvas_draw_str(canvas, 4, 53, "sanity. Lights keep IT away.");
        canvas_draw_str(canvas, 4, 62, "Back: title");
        break;
    case ScreenRoom: {
        build_choices(app);
        draw_header(canvas, ROOM_NAME[app->room]);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 22, ROOM_DESC[app->room][0]);
        canvas_draw_str(canvas, 4, 31, ROOM_DESC[app->room][1]);
        snprintf(
            buf,
            sizeof(buf),
            "Batt %d%%  Sanity %d/10%s%s",
            app->battery,
            app->sanity,
            app->has_key ? "  KEY" : "",
            app->has_doll ? "  DOLL" : "");
        canvas_draw_str(canvas, 4, 41, buf);
        // up to 2 visible choices would cramp; show all, small rows
        uint8_t max_rows = 2;
        uint8_t start = 0;
        if(app->sel >= max_rows) start = app->sel - max_rows + 1;
        for(uint8_t i = 0; i < max_rows && start + i < app->choice_count; i++) {
            uint8_t idx = start + i;
            uint8_t y = 52 + i * 10;
            if(idx == app->sel) {
                canvas_draw_box(canvas, 2, y - 8, 124, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 8, y, app->choices[idx]);
            canvas_set_color(canvas, ColorBlack);
        }
        break;
    }
    case ScreenText:
        draw_header(canvas, app->text_title);
        canvas_set_font(canvas, FontSecondary);
        for(int i = 0; i < 3; i++)
            canvas_draw_str(canvas, 4, 26 + i * 11, app->text_lines[i]);
        canvas_draw_str(canvas, 4, 62, "OK: continue");
        break;
    case ScreenEnding: {
        const char* title = "";
        const char* l1 = "";
        const char* l2 = "";
        switch(app->ending) {
        case EndEscape:
            title = "YOU ESCAPED";
            l1 = "Cold night air. You run";
            l2 = "and never look back.";
            break;
        case EndMadness:
            title = "MADNESS";
            l1 = "The whispering wins.";
            l2 = "You belong to the house.";
            break;
        case EndCaught:
            title = "IT FOUND YOU";
            l1 = "The dark closes in.";
            l2 = "No one hears you scream.";
            break;
        case EndSecret:
            title = "SECRET ENDING";
            l1 = "The doll screams as it";
            l2 = "burns. Dawn. You are free.";
            break;
        default:
            break;
        }
        draw_header(canvas, title);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 26, l1);
        canvas_draw_str(canvas, 4, 37, l2);
        snprintf(buf, sizeof(buf), "Turns: %d", app->turns);
        canvas_draw_str(canvas, 4, 48, buf);
        canvas_draw_str(canvas, 4, 62, "OK: play again  Back: exit");
        break;
    }
    }
}

static void input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

static void handle_input(App* app, InputEvent* e) {
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return;
    switch(app->screen) {
    case ScreenTitle:
        if(e->key == InputKeyOk)
            new_game(app);
        else if(e->key == InputKeyDown)
            app->screen = ScreenHelp;
        else if(e->key == InputKeyBack)
            app->running = false;
        break;
    case ScreenHelp:
        if(e->key == InputKeyBack || e->key == InputKeyOk) app->screen = ScreenTitle;
        break;
    case ScreenRoom:
        build_choices(app);
        if(e->key == InputKeyUp && app->sel > 0) app->sel--;
        if(e->key == InputKeyDown && app->sel + 1 < app->choice_count) app->sel++;
        if(e->key == InputKeyOk && app->choice_count > 0)
            do_action(app, app->choice_action[app->sel]);
        if(e->key == InputKeyBack) app->screen = ScreenTitle;
        break;
    case ScreenText:
        if(e->key == InputKeyOk || e->key == InputKeyBack) app->screen = ScreenRoom;
        break;
    case ScreenEnding:
        if(e->key == InputKeyOk)
            new_game(app);
        else if(e->key == InputKeyBack)
            app->running = false;
        break;
    }
}

int32_t darkness_at_home_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->screen = ScreenTitle;
    app->running = true;
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(app->running) {
        if(furi_message_queue_get(app->queue, &event, 100) == FuriStatusOk) {
            handle_input(app, &event);
            view_port_update(app->view_port);
        }
    }

    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
