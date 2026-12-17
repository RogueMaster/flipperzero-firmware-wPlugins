/* The app: splash, menu, picker and game views, driven from the dispatcher's tick.
 * The event loop runs here while View draws run on the GUI thread, so the core is
 * stepped here and the draw callback only blits finished bytes. */
#include "vmzero_i.h"

#include <furi_hal.h>
#include <string.h>

#define TAG "VMZero"

/* ---- the run loop ------------------------------------------------------- */

/* Buttons are active low except OK, which idles low and reads high: inverting it
 * would report A permanently held, and several games wait for its release before
 * drawing at all. */
static bool vmu_button_pressed(const GpioPin* pin) {
    return !furi_hal_gpio_read(pin);
}

static bool vmu_button_ok_pressed(void) {
    return furi_hal_gpio_read(&gpio_button_ok);
}

/* Back is the VMU's A and OK its B: A is the playing button, and OK sits in the
 * middle of the d-pad where it cannot be pressed while steering. Back is withheld
 * only while the hold gesture claims it. */
static unsigned vmu_buttons(const VmuApp* app) {
    unsigned bits = 0;
    if(vmu_button_pressed(&gpio_button_up)) bits |= VMU_BTN_UP;
    if(vmu_button_pressed(&gpio_button_down)) bits |= VMU_BTN_DOWN;
    if(vmu_button_pressed(&gpio_button_left)) bits |= VMU_BTN_LEFT;
    if(vmu_button_pressed(&gpio_button_right)) bits |= VMU_BTN_RIGHT;
    if(vmu_button_ok_pressed()) bits |= VMU_BTN_B;
    if(!app->hold_fired && vmu_button_pressed(&gpio_button_back)) bits |= VMU_BTN_A;
    return bits;
}

static bool vmu_load_game(VmuApp* app, const char* path);
static void vmu_save(VmuApp* app);
static void vmu_restore_sav(VmuApp* app);
static void vmu_sound(VmuApp* app);
static void vmu_sound_stop(VmuApp* app);
static void vmu_publish(VmuApp* app, uint32_t now_ms);
static void vmu_show_menu(VmuApp* app);
static void vmu_splash_dismiss(VmuApp* app);
static void vmu_menu_chosen(void* context, uint32_t index);

/* Every way out of a game commits the same way, so there is one definition of
 * "left the game": stop the noise, save, stop stepping, and show the menu.
 * `resumable` is false only when the core itself is finished -- a game that
 * called EXIT_EX is parked at a BIOS address and will not run again, so it must
 * not be left loaded, or the menu would offer to resume a dead screen. */
static void vmu_leave_game(VmuApp* app, bool resumable) {
    vmu_sound_stop(app); /* a game left making a noise must not keep the speaker */
    vmu_save(app); /* leaving the game is the ordinary commit point */
    app->running = false;
    if(!resumable) app->has_game = false;
    vmu_show_menu(app);
}

/* Exit once at most: the dispatcher's event queue is not drained after stop(), so
 * a second request could block forever on a full queue. */
static void vmu_request_exit(VmuApp* app) {
    if(app->exit_sent) return;
    app->exit_sent = true;
    view_dispatcher_send_custom_event(app->dispatcher, VmuEventExit);
}

/* Back held while playing stops the game. Holding longer must not repeat, so
 * `hold_fired` fires once per press until Back is released. */
static void vmu_hold_back(VmuApp* app) {
    if(!app->has_game || !app->running) return;
    vmu_leave_game(app, true); /* Back: the game stays loaded, so Resume works */
}

/* Loads on this thread, between frames: an SD read can take milliseconds. */
static void vmu_start_pending_load(VmuApp* app) {
    if(!app->load_pending) return;
    app->load_pending = false;
    app->has_game = vmu_load_game(app, app->path);
    if(app->has_game) vmu_restore_sav(app);
    app->running = app->has_game;
    /* vmu_load_game() explains a failure in app->message, which the menu shows
     * under its header. A load that worked must not inherit a stale error. */
    if(app->has_game) app->message[0] = '\0';
    view_commit_model(app->emulator_view, true);
}

/* Called by the dispatcher's event loop every VMU_FRAME_US: one frame of VMU
 * time, and a redraw. */
static void vmu_tick(void* context) {
    VmuApp* app = context;
    const uint32_t now = furi_get_tick();

    /* The splash runs on its own 24 Hz clock rather than the tick's 60 Hz, for
     * the reason in VMU_DRAW_HZ. Paced off the clock, not by counting ticks, so
     * the duration holds if the tick rate changes. */
    if(!app->splash_done && now >= app->splash_next_ms) {
        app->splash_next_ms = now + VMU_SPLASH_MIN_MS;
        if(app->splash_step < VMU_SPLASH_STEPS) {
            app->splash_step++;
            view_commit_model(app->splash_view, true);
        } else if(app->splash_hold > 0) {
            /* The whole spiral is on screen. Nothing about it changes, so there
             * is nothing to push -- just spend the frames it is held for. */
            app->splash_hold--;
        } else {
            vmu_splash_dismiss(app);
            return;
        }
    }

    vmu_start_pending_load(app);

    /* The hold gesture, playing only: Back is the game's A there, so this is how a
     * long A press is told from a request for the menu. `hold_fired` withholds A
     * while the gesture is claimed, so one press cannot be both a jump and a jump
     * out. */
    bool watching = app->has_game && app->running && !app->in_browser;
    if(watching && vmu_button_pressed(&gpio_button_back)) {
        app->back_held_us += VMU_FRAME_US;
        if(!app->hold_fired && app->back_held_us >= VMU_HOLD_BACK_MS * 1000u) {
            app->hold_fired = true;
            vmu_hold_back(app);
        }
    } else {
        app->back_held_us = 0;
        app->hold_fired = false;
    }

    if(!app->has_game || !app->running) return;

    /* A port interrupt clears HALT inside vmu_core_run(), so running again with
     * the buttons held is what the hardware does. Checked before sleeping so a
     * press landing on this tick is not swallowed. */
    unsigned buttons = vmu_buttons(app);

    /* VMU time follows real time, clamped, as upstream's front end does: a
     * slow frame stretches VMU time rather than speeding the game up. */
    vmu_core_set_buttons(app->core, buttons);
    vmu_core_run(app->core, VMU_FRAME_US);

    /* A game that calls EXIT_EX never returns, leaving its last picture on a CPU
     * that will not run again. That is a game that has decided it is over -- the
     * player finished it, or the card's own timer did -- so go back to the menu
     * rather than sit on the dead screen, and drop it: the BIOS does not return
     * to a game that left this way, so there is nothing to resume. */
    if(vmu_core_bios_exit(app->core) == VMU_BIOS_EXIT_EX) {
        vmu_leave_game(app, false);
        return;
    }

    /* No host-side sleep. A game can switch its own LCD off -- four in vmu_pack
     * do, LinearWatch and SkiesOfArcadiaPinataQuest at about 59.5 s, an idle
     * auto-off -- but that only clears the display-enable bit: the game keeps its
     * picture, no input turns the bit back on, and the CPU simply halts waiting
     * for an interrupt. Blanking the panel on that register hid a game that was
     * still there and locked the screen dark for good, because waking never
     * changed the bit. The Flipper darkens its own backlight when idle anyway. */

    vmu_sound(app);
    vmu_publish(app, furi_get_tick());
}

/* The VMU's buzzer, on the Flipper's speaker. The core already decodes it: one
 * timer period in units of 1/6 the 32,768 Hz quartz cycle, which is a frequency
 * of 196608/period Hz. No buffer, no sample rate, nothing to allocate.
 *
 * Notes the PWM cannot reach (its ceiling is 42667 Hz) are dropped rather than
 * clamped or octave-folded: everything above 49 kHz is ultrasonic, and the only
 * notes in vmu_pack above the ceiling are 49152, 65536 and 98304 Hz -- the
 * timer's own minimum periods, i.e. a deliberate "as high as possible" from the
 * game. Folding them down would sound like real notes the game never asked for;
 * silence is the truthful answer. Losing them costs no melody, because no
 * audible note is affected. */
/* The user's speaker volume, 0..1, from the notification service's own settings
 * file. Read rather than applied by the system: furi_hal_speaker_start() sets the
 * PWM duty from whatever it is given and knows nothing about settings, so a host
 * that calls it directly bypasses the slider completely. Falls back to full
 * volume -- never silence -- when the file is missing or unrecognised, so a device
 * that has never saved settings still plays. */
static float vmu_sound_volume(VmuApp* app) {
    /* Mirrors NotificationSettings, which is not in the SDK: version, then three
     * floats. Only version and speaker_volume are read, but the file must be read
     * whole to find them. */
    struct {
        uint8_t version;
        float display_brightness;
        float led_brightness;
        float speaker_volume;
        uint32_t display_off_delay_ms;
        int8_t contrast;
        uint8_t vibro_on;
    } settings;
    static const uint8_t expected_version = 0x02;
    float volume = 1.0f;

    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, VMU_NOTIFICATION_SETTINGS, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_read(file, &settings, sizeof settings) == sizeof settings &&
           settings.version == expected_version) {
            volume = settings.speaker_volume;
        }
    }
    storage_file_close(file);
    storage_file_free(file);

    if(volume < 0.0f) volume = 0.0f;
    if(volume > 1.0f) volume = 1.0f;
    return volume;
}

static void vmu_sound(VmuApp* app) {
    unsigned period = 0, pulse = 0;
    if(!vmu_core_tone(app->core, &period, &pulse) || period < VMU_TONE_MIN_PERIOD) {
        vmu_sound_stop(app);
        return;
    }

    /* The user's setting is the whole of the volume control, with no local
     * constant on top: at 100% this is the HAL's full 50% duty square wave, which
     * is as loud as the speaker goes. */
    float volume = vmu_sound_volume(app);
    if(volume <= 0.0f) { /* the slider is at zero: say nothing */
        vmu_sound_stop(app);
        return;
    }

    /* Ownership can be lost while this loop runs -- the notification service takes
     * the speaker for its own sequences -- and a released speaker still reports a
     * frequency, so a stale `tone_on` would keep calling start() on a mutex we no
     * longer hold. The HAL does not check that, but release() does, so the check
     * is repeated here and the flag re-synced when it disagrees. */
    if(app->tone_on && !furi_hal_speaker_is_mine()) {
        app->tone_on = false;
        app->tone_period = 0;
    }
    if(!app->tone_on) {
        if(!furi_hal_speaker_acquire(0)) return; /* something else owns it */
        app->tone_on = true;
        app->tone_period = 0; /* the note below must be sent */
    }

    if(period == app->tone_period) return;

    app->tone_period = period;
    furi_hal_speaker_start(VMU_TONE_HZ(period), volume);
}

static void vmu_sound_stop(VmuApp* app) {
    if(!app->tone_on) return;
    app->tone_on = false;
    app->tone_period = 0;
    /* release() furi_checks that the mutex is ours, so only release what we still
     * hold; if the service took it, stopping is its business, not ours. */
    if(!furi_hal_speaker_is_mine()) return;
    furi_hal_speaker_stop();
    furi_hal_speaker_release();
}

/* Compose on the thread that owns the core and push only what is worth pushing:
 * each redraw ships the whole 1 KiB framebuffer, so frames are capped at
 * VMU_DRAW_HZ and identical ones dropped. The core steps at 60 Hz either way. */
static void vmu_publish(VmuApp* app, uint32_t now_ms) {
    uint8_t* back = app->frames[app->back];

    vmu_screen_render(app->core, back, &app->frame_on);

    if(app->shown_valid && now_ms - app->drawn_at_ms < VMU_DRAW_MIN_MS) {
        return;
    }
    /* A static picture -- a paused game, a "Game Over" -- would otherwise be
     * retransmitted every frame for pixels that cannot change. */
    if(app->shown_valid && memcmp(back, app->shown, VMU_FRAME_BYTES) == 0) {
        return;
    }

    memcpy(app->shown, back, VMU_FRAME_BYTES);
    app->shown_valid = true;
    app->drawn_at_ms = now_ms;
    /* Publish by flipping, so the GUI thread only reads a frame completed before
     * the flip: a single buffer showed as streaking. A View does not redraw on its
     * own; view_dispatcher_add_view() installed the update callback. */
    app->front = app->back;
    app->back ^= 1;
    view_commit_model(app->emulator_view, true);
}

/* Compose and publish unconditionally: both savings have to be bypassed when the
 * picture must change now (a game was loaded or resumed). */
static void vmu_compose(VmuApp* app) {
    vmu_screen_render(app->core, app->frames[app->back], &app->frame_on);
    memcpy(app->shown, app->frames[app->back], VMU_FRAME_BYTES);
    app->shown_valid = true;
    app->drawn_at_ms = furi_get_tick();
    app->front = app->back;
    app->back ^= 1;
}

/* Show a game. Only ever called with one loaded, so there is no "no game"
 * branch to get wrong. */
static void vmu_show_emulator(VmuApp* app) {
    app->in_browser = false;
    view_dispatcher_switch_to_view(app->dispatcher, VmuViewEmulator);
    vmu_compose(app);
    view_commit_model(app->emulator_view, true);
}

/* ---- the menu ----------------------------------------------------------- */

/* One view, two menus: `has_game` decides which, and the option indices mean the
 * same in both (see VmuMenu), so this is the only place that has to know. */
static void vmu_menu_refill(VmuApp* app) {
    submenu_reset(app->menu);

    if(app->has_game) {
        /* The game's name is the header: it is what the options act on. */
        const char* name = strrchr(app->path, '/');
        submenu_set_header(app->menu, name ? name + 1 : app->path);
        submenu_add_item(app->menu, "Resume", VmuMenuPlay, vmu_menu_chosen, app);
        submenu_add_item(app->menu, "Switch game...", VmuMenuOther, vmu_menu_chosen, app);
    } else {
        /* No game to name, so the header is the app's -- unless a load just failed,
         * which leaves no game loaded and so makes this the only place its reason
         * can appear. Otherwise it teaches the gesture the next screen needs. */
        if(app->message[0]) {
            submenu_set_header(app->menu, app->message);
        } else {
            submenu_set_header(app->menu, "hold Back to exit game");
        }
        submenu_add_item(app->menu, "Select a game...", VmuMenuPlay, vmu_menu_chosen, app);
    }
    submenu_add_item(app->menu, "Exit", VmuMenuExit, vmu_menu_chosen, app);

    /* The first option is the reason the menu was opened, so it starts there. */
    submenu_set_selected_item(app->menu, VmuMenuPlay);
}

/* Show the menu. Which one comes from `has_game`, so callers only stop or start
 * playing and ask for this. */
static void vmu_show_menu(VmuApp* app) {
    app->in_browser = false;
    vmu_menu_refill(app);
    view_dispatcher_switch_to_view(app->dispatcher, VmuViewMenu);
}

/* The splash is over: watched to the end, or dismissed by a press. It does not
 * come back -- this is a launch screen, not a screen saver -- so the flag stays
 * set and the tick stops looking. */
static void vmu_splash_dismiss(VmuApp* app) {
    app->splash_done = true;
    app->splash_step = VMU_SPLASH_STEPS;
    vmu_show_menu(app);
}

/* An option was chosen. */
static void vmu_menu_chosen(void* context, uint32_t index) {
    VmuApp* app = context;

    switch(index) {
    case VmuMenuPlay:
        if(app->has_game) {
            /* Resume: the core was left exactly where the game stopped, so
             * there is nothing to reload. */
            app->running = true;
            vmu_show_emulator(app);
        } else {
            view_dispatcher_switch_to_view(app->dispatcher, VmuViewBrowser);
            app->in_browser = true;
        }
        break;
    case VmuMenuOther:
        view_dispatcher_switch_to_view(app->dispatcher, VmuViewBrowser);
        app->in_browser = true;
        break;
    case VmuMenuExit:
        vmu_request_exit(app);
        break;
    default:
        break;
    }
}

/* The submenu does not consume Back, so it arrives here: on the menu it leaves
 * the app, and in the picker it goes up a level. A tap is enough on the menu,
 * where Back is not competing with the game's A. */
static bool vmu_navigation_event(void* context) {
    VmuApp* app = context;
    if(app->in_browser) {
        vmu_show_menu(app);
    } else {
        vmu_request_exit(app);
    }
    return true;
}

/* ---- the splash --------------------------------------------------------- */

/* The splash view gets a model like the emulator's: a draw callback receives its
 * model, and there is no way to reach the View (and so its context) from the
 * Canvas. */
static void vmu_splash_view_draw(Canvas* canvas, void* model) {
    VmuApp* app = *(VmuApp**)model;
    vmu_splash_draw(canvas, app->splash_step, VMU_SPLASH_STEPS);
}

/* Any press ends the splash: the player asked for the app, not the animation.
 * Consumed rather than passed on, so the press does not also act on the menu. */
static bool vmu_splash_view_input(InputEvent* event, void* context) {
    VmuApp* app = context;
    if(event->type != InputTypePress && event->type != InputTypeShort &&
       event->type != InputTypeLong)
        return false;
    vmu_splash_dismiss(app);
    return true;
}

/* ---- the emulator view -------------------------------------------------- */

/* A draw callback receives its *model*, not the view context, and the model is
 * NULL unless one was allocated. Runs on the GUI thread, so it only blits bytes
 * the app thread already composed. */
static void vmzero_draw(Canvas* canvas, void* model) {
    VmuApp* app = *(VmuApp**)model;

    vmu_screen_blit(canvas, app->frames[app->front]);
}

/* Only OK needs handling here: Back is read as GPIO in vmu_tick, and consuming
 * it here would stop the dispatcher's navigation callback ever seeing it. */
static bool vmzero_input(InputEvent* event, void* context) {
    VmuApp* app = context;

    /* An unconsumed Back reaches the navigation callback, which switches views
     * and repaints once per A press -- and A is most presses in a game. The hold
     * gesture reads the pin directly, so consuming Back costs nothing. */
    if(event->key == InputKeyBack && app->running) return true;

    /* Playing: OK is the VMU's B, which vmu_buttons() already reads as GPIO. */
    return false;
}

/* ---- picking a game ----------------------------------------------------- */

/* Record the path and let the tick load it, so the SD read does not happen inside
 * the browser's own event. Switch to the emulator view now: it draws nothing
 * useful for one frame, and the tick composes straight after. */
static void vmu_browser_chosen(void* context) {
    VmuApp* app = context;
    snprintf(app->path, sizeof(app->path), "%s", furi_string_get_cstr(app->browser_path));
    app->load_pending = true;
    app->in_browser = false;
    view_dispatcher_switch_to_view(app->dispatcher, VmuViewEmulator);
}

static bool vmu_custom_event(void* context, uint32_t event) {
    VmuApp* app = context;
    if(event != VmuEventExit) return false;
    view_dispatcher_stop(app->dispatcher);
    return true;
}

/* ---- saves -------------------------------------------------------------- */

/* A game saves by rewriting bytes *inside its own .VMS file*: there is no save
 * area and no directory entry, because on a real VMU the high scores live in the
 * game's own file and the card cannot tell which bytes they are. So a save is a
 * diff of the live flash against the .VMS on disk.
 *
 * The diff streams a block at a time with the .VMS as the baseline rather than
 * keeping a copy in RAM: the file is already on the card, so this costs 512 bytes
 * of scratch instead of duplicating the game. It also means a .sav cannot drift
 * from the .VMS it belongs to.
 *
 * One .sav per game, beside it with the same stem: this is a memory card, not an
 * emulator with save slots. */
#define VMU_SAV_MAGIC "VZS1"
#define VMU_SAV_BLOCK 512

/* "…/Game.vms" -> "…/Game.sav", in the same directory. */
static void vmu_sav_path(const char* vms, char* out, size_t size) {
    snprintf(out, size, "%s", vms);
    size_t len = strlen(vms);
    if(len >= 4) snprintf(out + len - 4, size - (len - 4), VMU_SAV_EXT);
}

/* Write the diff to <stem>.sav.
 *
 * Called on every way out of a game -- back to the menu, the game ending itself,
 * and app exit -- because a card commits its flash when the game stops, and
 * losing scores to a mid-game exit is the annoying case. All of them go through
 * here so there is one definition of "saved"; the dirty check makes the common
 * "nothing was written" an O(1) return. */
static void vmu_save(VmuApp* app) {
    if(!app->has_game || !app->core) return;
    if(vmu_core_flash_dirty(app->core) < 0) return; /* nothing written */

    char sav[160];
    vmu_sav_path(app->path, sav, sizeof sav);

    File* game = storage_file_alloc(app->storage);
    if(!storage_file_open(game, app->path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(game);
        return;
    }

    /* Written to a temporary first, so a full or removed card cannot leave a
     * half-written file where a working save used to be. */
    char tmp[168];
    snprintf(tmp, sizeof tmp, "%s.tmp", sav);
    File* out = storage_file_alloc(app->storage);
    bool ok = storage_file_open(out, tmp, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) ok = storage_file_write(out, VMU_SAV_MAGIC, 4) == 4;

    uint32_t limit = vmu_core_flash_len(app->core);
    const uint8_t* live = vmu_core_flash(app->core);
    uint64_t file_size = storage_file_size(game);
    size_t changed = 0;
    uint8_t orig[VMU_SAV_BLOCK];

    for(uint32_t off = 0; ok && off < limit; off += VMU_SAV_BLOCK) {
        /* Past the end of the .VMS reads as zero, exactly as loading it does. */
        memset(orig, 0, sizeof orig);
        if(off < file_size) {
            size_t want = (size_t)(file_size - off);
            if(want > sizeof orig) want = sizeof orig;
            /* A short read would compare against the wrong bytes, so fail the save
             * rather than persist nonsense. */
            if(storage_file_read(game, orig, want) != want) {
                ok = false;
                break;
            }
        }

        uint32_t n = limit - off < VMU_SAV_BLOCK ? limit - off : VMU_SAV_BLOCK;
        const uint8_t* mine = live + off;
        if(memcmp(mine, orig, n) == 0) continue;

        /* Runs, not whole blocks, so the .sav is as small as the change really is
         * (the games measured write 1 to 1098 bytes, not 512 at a time). */
        uint32_t run_start = 0;
        for(uint32_t i = 0; ok && i <= n; i++) {
            bool differs = i < n && mine[i] != orig[i];
            if(differs && !run_start) run_start = i;
            if(!differs && run_start) {
                uint32_t at = off + run_start, len = i - run_start;
                ok = storage_file_write(out, &at, 4) == 4 &&
                     storage_file_write(out, &len, 4) == 4 &&
                     storage_file_write(out, mine + run_start, len) == len;
                changed += len;
                run_start = 0;
            }
        }
    }

    /* A trailing -1 marks a complete file, so a torn write is rejected on load
     * instead of being applied as a partial save. */
    uint32_t end = 0xffffffffu;
    if(ok) ok = storage_file_write(out, &end, 4) == 4;
    storage_file_close(out);
    storage_file_free(out);
    storage_file_close(game);
    storage_file_free(game);

    if(!ok) {
        storage_common_remove(app->storage, tmp);
        return;
    }
    storage_common_remove(app->storage, sav);
    if(changed) {
        storage_common_rename(app->storage, tmp, sav);
    } else {
        /* The game wrote back the same bytes: there is no save to keep, and a
         * stale one from an earlier session must not survive. */
        storage_common_remove(app->storage, tmp);
    }
    vmu_core_flash_clean(app->core);
}

/* Apply <stem>.sav over the freshly loaded .VMS. Anything unreadable, torn or out
 * of range is skipped: the .VMS alone is a valid game, so a bad save must never
 * stop one starting. */
static void vmu_restore_sav(VmuApp* app) {
    char sav[160];
    vmu_sav_path(app->path, sav, sizeof sav);

    File* file = storage_file_alloc(app->storage);
    if(!storage_file_open(file, sav, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(file);
        return;
    }

    uint32_t limit = vmu_core_flash_len(app->core);
    uint8_t* live = vmu_core_flash_mut(app->core);
    char magic[4];
    size_t applied = 0;

    if(storage_file_read(file, magic, 4) == 4 && memcmp(magic, VMU_SAV_MAGIC, 4) == 0) {
        for(;;) {
            uint32_t at, len;
            if(storage_file_read(file, &at, 4) != 4) break;
            if(at == 0xffffffffu) break; /* complete */
            if(storage_file_read(file, &len, 4) != 4) break;
            if(at >= limit) break;
            if(len > limit - at) len = limit - at;
            /* In pieces: a run may cover the whole card. */
            uint32_t done = 0;
            while(done < len) {
                uint8_t buf[64];
                uint32_t n = len - done < sizeof buf ? len - done : sizeof buf;
                if(storage_file_read(file, buf, n) != n) break;
                memcpy(live + at + done, buf, n);
                done += n;
            }
            if(done < len) break;
            applied += len;
        }
    }
    storage_file_close(file);
    storage_file_free(file);

    if(applied) FURI_LOG_I(TAG, "restored %u bytes of save", (unsigned)applied);
    /* The .VMS plus what was just applied is now the card, so nothing is pending. */
    vmu_core_flash_clean(app->core);
}

/* ---- loading ------------------------------------------------------------ */

/* Read a .VMS straight into the core's own flash: no second buffer, and no
 * card layout, because a game's bytes belong at block 0.
 *
 * The card is sized to this game rather than to the BIOS's 64 KiB maximum. The
 * median game is 15 KiB, so a fixed allocation would waste three quarters of it,
 * and the write path cannot reach past a game's own blocks (see game_blocks), so
 * nothing is lost. Measured on all 126 games in vmu_pack: identical frames, icons
 * and flash bytes versus a fixed 64 KiB card, with random input. */
static bool vmu_load_game(VmuApp* app, const char* path) {
    File* file = storage_file_alloc(app->storage);
    DateTime now;
    uint32_t want;
    size_t loaded;

    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(file);
        snprintf(app->message, sizeof(app->message), "Cannot open that file");
        return false;
    }

    /* Blocks are the unit the VMU addresses cards in, so round up to one. */
    want = ((uint32_t)storage_file_size(file) + 511u) & ~511u;
    if(want == 0) {
        storage_file_close(file);
        storage_file_free(file);
        snprintf(app->message, sizeof(app->message), "That file is empty");
        return false;
    }
    if(want > VMU_FLASH_BYTES) want = VMU_FLASH_BYTES;

    /* Sized before reading, since the read goes directly into the new card. On
     * failure the old core is already gone, so drop the game rather than leave
     * anything pointing at freed memory. */
    vmu_core_destroy(app->core);
    app->core = vmu_core_create_sized(want);
    if(!app->core) {
        storage_file_close(file);
        storage_file_free(file);
        snprintf(app->message, sizeof(app->message), "Not enough memory");
        return false;
    }

    loaded = storage_file_read(file, vmu_core_flash_mut(app->core), want);
    storage_file_close(file);
    storage_file_free(file);

    furi_hal_rtc_get_datetime(&now);
    vmu_core_reset(app->core);
    vmu_core_set_datetime(
        app->core, now.year, now.month, now.day, now.hour, now.minute, now.second);
    FURI_LOG_I(TAG, "loaded %s (%u of %u bytes)", path, (unsigned)loaded, (unsigned)want);
    return true;
}

/* ---- the app ------------------------------------------------------------ */

int32_t vmzero_app(void* p) {
    UNUSED(p);
    VmuApp* app = malloc(sizeof(VmuApp));

    if(!app) return -1;
    memset(app, 0, sizeof(VmuApp));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->gui = furi_record_open(RECORD_GUI);

    /* No core yet: it is allocated per game, sized to that game (see
     * vmu_load_game), so the app holds only a few KiB until one is chosen. */

    storage_common_mkdir(app->storage, VMU_APPS_PATH);

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, vmu_custom_event);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, vmu_navigation_event);
    /* The emulator runs from this tick: real timer, on this thread. */
    view_dispatcher_set_tick_event_callback(app->dispatcher, vmu_tick, VMU_FRAME_US / 1000);

    app->browser_path = furi_string_alloc();
    app->browser = file_browser_alloc(app->browser_path);
    file_browser_configure(app->browser, VMU_EXTENSION, VMU_APPS_PATH, false, true, NULL, false);
    /* configure() + start(): start() allocates the worker the view's input
     * handler relies on; without it the first keypress crashes. */
    furi_string_set_str(app->browser_path, VMU_APPS_PATH);
    file_browser_start(app->browser, app->browser_path);
    file_browser_set_callback(app->browser, vmu_browser_chosen, app);
    view_dispatcher_add_view(app->dispatcher, VmuViewBrowser, file_browser_get_view(app->browser));

    app->emulator_view = view_alloc();
    view_allocate_model(app->emulator_view, ViewModelTypeLockFree, sizeof(VmuApp*));
    *(VmuApp**)view_get_model(app->emulator_view) = app;
    view_set_context(app->emulator_view, app);
    view_set_draw_callback(app->emulator_view, vmzero_draw);
    view_set_input_callback(app->emulator_view, vmzero_input);
    view_dispatcher_add_view(app->dispatcher, VmuViewEmulator, app->emulator_view);

    app->splash_view = view_alloc();
    view_allocate_model(app->splash_view, ViewModelTypeLockFree, sizeof(VmuApp*));
    *(VmuApp**)view_get_model(app->splash_view) = app;
    view_set_context(app->splash_view, app);
    view_set_draw_callback(app->splash_view, vmu_splash_view_draw);
    view_set_input_callback(app->splash_view, vmu_splash_view_input);
    view_dispatcher_add_view(app->dispatcher, VmuViewSplash, app->splash_view);

    /* Items are added by vmu_menu_refill(), which knows both menus. The submenu's
     * own input callback and context must be left alone, or D-pad and OK stop
     * working. */
    app->menu = submenu_alloc();
    app->menu_view = submenu_get_view(app->menu);
    view_dispatcher_add_view(app->dispatcher, VmuViewMenu, app->menu_view);

    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    /* The splash first: the app's one drawing of itself. The menu is built when
     * the splash ends, not here, so nothing is refilled twice. */
    app->splash_step = 0;
    app->splash_hold = VMU_SPLASH_HOLD_FRAMES;
    view_dispatcher_switch_to_view(app->dispatcher, VmuViewSplash);
    view_dispatcher_run(app->dispatcher);

    view_dispatcher_remove_view(app->dispatcher, VmuViewSplash);
    view_free(app->splash_view);
    view_dispatcher_remove_view(app->dispatcher, VmuViewMenu);
    view_dispatcher_remove_view(app->dispatcher, VmuViewEmulator);
    view_free(app->emulator_view);
    submenu_free(app->menu);
    view_dispatcher_remove_view(app->dispatcher, VmuViewBrowser);
    file_browser_stop(app->browser); /* frees the worker that start() allocated */
    file_browser_free(app->browser);
    furi_string_free(app->browser_path);
    view_dispatcher_free(app->dispatcher);

    /* Never hand the Flipper back to the desktop with a dark screen and no light,
     * or with the speaker still claimed. */
    furi_hal_light_set(LightBacklight, 0xff);
    vmu_sound_stop(app);
    vmu_save(app); /* last chance: the game may never have slept or been left */

    vmu_core_destroy(app->core);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    free(app);
    return 0;
}
