# Flipper Zero Display, Input, and Rendering Spec for 2D Games

Scope: official firmware SDK (`furi`, `gui/gui.h`, `gui/view_port.h`, `gui/canvas.h`, `input/input.h`) for C FAP games. This document describes the hardware and SDK behavior that determines frame rate, latency, and drawing cost. Confidence tags: **[H]** verified in current firmware source or official documentation; **[M]** one credible source or reasoned inference; **[L]** estimate, not independently measured on hardware.

## 1. Display hardware

| Property | Value | Confidence |
|---|---|---|
| Resolution | 128 x 64 pixels, 1-bit monochrome, 1.4 inch diagonal; 1024 bytes per frame | [H] |
| Panel / module | Schematic LCD part: EastRising `ERC12864FAMF03-1-S7`; family datasheet: FSTN Positive, amber backlight, ST7567S | [M] |
| Controller | Sitronix ST7567 (official). Firmware also supports ST7565 on ERC v1 hardware | [H] |
| Interface | SPI, mode 0, 4 MHz, on SPI2 (shared with microSD) | [H] |
| Geometry | Active area 31.97 x 16.93 mm; implied pitch ~0.25 x 0.265 mm; dot ~0.22 x 0.235 mm (typical); about 4 px/mm | [M] |
| Backlight | Edge/side-lit amber LED through a light guide; LP5562 white channel, 0-255; family datasheet 45 mA typ, 60 mA max | [M] |
| Contrast | ST7567 electronic volume set by firmware: EV 32 (ERC panels), EV 28 (MGG panels); user contrast setting adds an offset | [H] |

The panel is a passive-matrix FSTN (film-compensated super-twisted nematic) LCD, not an OLED, e-ink, or Sharp Memory LCD. It is reflective/transflective and readable in daylight with the backlight off. There is no per-pixel brightness: every pixel is either on or off. There is also no public app API for contrast; the firmware/notification settings own it. ([Tech specs](https://docs.flipper.net/zero/development/hardware/tech-specs), [schematic](https://docs.flipper.net/zero/development/hardware/schematic), [panel datasheet](https://www.buydisplay.com/download/manual/ERC12864-1-S7_Series_Datasheet.pdf), [u8g2 glue](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/lib/u8g2/u8g2_glue.c))

### Color semantics
`canvas.h` defines `ColorWhite = 0x00`, `ColorBlack = 0x01`, `ColorXOR = 0x02`. These are not literal colors:

- `ColorWhite` (0) clears the pixel bit to 0. On the FSTN-positive panel this is the light background.
- `ColorBlack` (1) sets the pixel bit to 1. This is a dark/black dot.
- `ColorXOR` (2) toggles the bit, which is useful for cursors and collision flashes but is slower than plain fills.
- `canvas_reset()` restores defaults: black draw color, `FontSecondary`, left-to-right; `canvas_invert_color()` flips the current draw color.
- `canvas_set_bitmap_mode(canvas, true)` makes 0 bits transparent and draws only 1 bits in the current color. With alpha mode off, a bitmap writes both 0 and 1 pixels.

### What the physical size means for sprites and text
At about 0.25 mm per pixel, 1 px is roughly 0.25 mm, 4 px roughly 1 mm, and 8 px roughly 2 mm. The 5x7-ish `FontSecondary` glyph is only about 1.3 x 1.8 mm; `FontPrimary` is 8 px high. The Flipper is normally viewed at 30-40 cm, so:

- Treat pixels as square (pitch aspect is 0.25/0.265, about 0.94; no correction is worth it).
- Draw at 1:1 pixel scale. There is no runtime scaling or rotation of arbitrary sprites, only icon rotation in 90-degree steps.
- Use 8x8 as the practical minimum for a recognizable game object, 12x12 to 16x16 for a player or enemy, and 1-2 px outlines on gameplay-critical objects. One-pixel details and one-pixel diagonal lines are visible but fragile and alias badly.
- No anti-aliasing, grayscale, or alpha gradients are possible. Use solid silhouettes, clear negative space, and dithering only for decoration. Dither patterns shimmer on a passive LCD and should not represent gameplay state.
- The FSTN response is slow for a game display. The firmware maintainer stated the physical refresh rate is below 20 FPS ([issue #3380](https://github.com/flipperdevices/flipperzero-firmware/issues/3380)). Fast 1-px motion smears; thick sprites and moderate speeds read better. Avoid full-screen inversion or flashing at high rate.

## 2. Display controller and framebuffer

There is no public `furi_hal_display` component in the current firmware. The GUI service owns the only display `Canvas`; low-level access happens through `lib/u8g2/u8g2_glue.c` and `u8x8_d_st756x_flipper` ([glue](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/lib/u8g2/u8g2_glue.c), [canvas.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/gui/canvas.c)).

- The driver initializes the ST756x with a 1 ms reset pulse, 1 ms post-reset wait, 1/64 duty and 1/9 bias, then sets regulation ratio, electronic volume, and power control. MGG v0+ and ERC v2 use ST7567 init; ERC v1 uses ST7565 init. Contrast bases differ (28 vs 32).
- SPI is 4 MHz, mode 0, using `furi_hal_spi_bus_handle_display` on SPI2. Each u8g2 byte transfer calls `furi_hal_spi_bus_tx` with blocking semantics. microSD shares SPI2, so storage I/O during a frame stalls display commits.
- The framebuffer is exactly 128 x 64 / 8 = **1024 bytes**, allocated by `u8g2_m_16_8_f`. `canvas_get_buffer_size()` returns 1024. The controller also has its own display RAM and continuously scans the panel from it; the MCU does not generate the panel scan timing.
- Buffer layout (`u8g2_ll_hvline_vertical_top_lsb`): eight pages of 128 bytes. For display pixel `(x, y)`, byte offset is `(y >> 3) * 128 + x`, bit is `1 << (y & 7)`, with LSB at the top of each 8-pixel page. This is confirmed in `u8g2_ll_hvline.c`. It is page-oriented, not row-major linear bitmap.

### Commit, buffering, and partial updates
- `canvas_commit(canvas)` calls `u8g2_SendBuffer()`. That sends all 8 pages: per page, 3 command bytes (column MSB/LSB, page) plus 128 data bytes, about 1048 bytes total, plus GPIO/CS/DC overhead. At 4 MHz, 1048 bytes x 8 bits / 4,000,000 = **about 2.1 ms** of wire time; assume roughly 2-3 ms with HAL overhead. [H for code and arithmetic]
- Updates are **full-frame only** through the public Canvas API. There is no dirty rectangle, no per-viewport flush, and no exposed `u8g2_UpdateDisplayArea` wrapper. `canvas_frame_set()` is GUI-internal framing, not a clip or partial-commit mechanism. [H]
- There is **no built-in double buffering**. The GUI owns one `Canvas` and one 1024-byte buffer. `gui_redraw()` calls `canvas_reset()`, invokes the viewport draw callback, then calls `canvas_commit()` once. [H]
- `canvas_commit()` in a ViewPort draw callback is wrong: the GUI commits after the callback returns. Only direct-draw mode calls `canvas_reset()` and `canvas_commit()` itself.
- There is no vsync/tearing handshake exposed to apps. Full-frame SPI updates are asynchronous to the panel scan; do not rely on tear-free presentation.
- Partial redraws are not worth fighting for: the fixed commit is only about 2-3 ms, while u8g2 drawing is usually the larger cost. If you need speed, reduce drawing work or write a prebuilt 1024-byte page buffer directly into `canvas_get_buffer()` (see section 4).

## 3. Rendering pipeline and refresh rate

### How a frame happens
1. App thread changes game state and calls `view_port_update(view_port)`.
2. `view_port_update()` briefly locks the viewport mutex (2-tick timeout), calls `gui_update()`, which sets `GUI_THREAD_FLAG_DRAW` on the GUI service thread. It does not draw synchronously. [H]
3. The GUI thread is event-driven: it waits on thread flags forever, processes all queued input first if `GUI_THREAD_FLAG_INPUT` is set, then if the draw flag is set it clears it and calls `gui_redraw()`. Repeated `view_port_update()` calls before the flag is consumed coalesce into one redraw. [H]
4. `gui_redraw()` locks the GUI mutex, calls `canvas_reset()`, selects the top enabled ViewPort on `GuiLayerFullscreen` (or Window/Desktop if no fullscreen), sets orientation and frame, calls your draw callback, and calls `canvas_commit()`. [H]
5. `canvas_commit()` sends the whole 1024-byte buffer over SPI; the ST7567 updates its display RAM and the panel scans it out.

Both the draw callback and the input callback run on the **GUI thread**, not on your app's main thread. The GUI service thread has a 2 KB stack. The draw callback holds the viewport mutex while it runs. Keep callbacks short and do not block. [H]

### Limits on achievable frame rate
| Stage | Practical limit | Confidence |
|---|---|---|
| Panel response | Maintainer states physical refresh is below 20 FPS; FSTN passive matrix smears fast motion | [M] |
| SPI commit | About 2.1-3 ms per full frame at 4 MHz | [H] |
| u8g2 drawing | Full-screen `canvas_draw_xbm` measured at **39 FPS** (about 25.6 ms/frame) on a `COMPACT=1` build; a custom bit-banded blit reached 194-222 FPS in the same test | [M] |
| Full-screen `draw_xbm` in an app | Mode 7 demo dropped from 60 to 45 FPS with `draw_xbm` alone (community report) | [M] |
| GUI/OS starvation | A 60 Hz tick app drew at only about 20 FPS while ticking every 16 ms; maintainer: leave the OS 2+ ticks during CPU-heavy work; everything else event-driven | [M] |
| Input | About 4 ms debounce; app frame quantization adds up to one frame | [H]/[M] |

The display controller itself can be driven much faster than the panel responds. Logical FPS and visible FPS are different numbers: a synthetic direct-draw test reported about 60+ FPS, while the maintainer notes the panel refresh is below 20 FPS. Use 20-30 FPS as the normal target; 10-12 FPS is common for slower puzzle/board games; 60 FPS is only useful for reducing input-to-next-frame delay on a fast driver loop, not for smoother visible motion. [M]

### Recommended game loop
Do not use a tight `while` loop with `furi_delay_ms(33)`: `furi_delay_ms()` adds one tick, and a busy loop can starve the low-priority timer thread that generates `Long`/`Repeat` and that `input.c` waits on during release. Let the message queue block for you. [H]

```c
#define FRAME_TICKS 33u /* 30 FPS */
uint32_t next_frame = furi_get_tick();
uint32_t last_frame = next_frame;
for(;;) {
    uint32_t now = furi_get_tick();
    uint32_t wait = ((int32_t)(next_frame - now) > 0) ? (next_frame - now) : 0;
    InputEvent event;
    if(furi_message_queue_get(queue, &event, wait) == FuriStatusOk) {
        if(event.key == InputKeyBack && event.type == InputTypeLong) break;
        game_on_key(&game, event.key); /* cheap: update intent, no allocation */
    }
    now = furi_get_tick();
    if((int32_t)(now - next_frame) >= 0) {
        uint32_t dt = now - last_frame;
        last_frame = now;
        if(dt > 100u) dt = 100u; /* clamp after a stall */
        game_update(&game, dt);
        view_port_update(vp);
        next_frame += FRAME_TICKS;
        if((int32_t)(next_frame - now) < 0) next_frame = now + FRAME_TICKS;
    }
}
```

Loop guidance:

- Pace with `furi_get_tick()` (`uint32_t`, 1 ms per tick) or `furi_delay_until_tick()`; `furi_delay_ms()` adds a tick and is not exact.
- Call `view_port_update()` once per rendered frame, not after every input event. Only call it when the frame is dirty; no redraw is needed for a static screen.
- Use a fixed simulation step (16 ms or 33 ms) with an accumulator if physics must be deterministic. Convert the elapsed `dt` with unsigned arithmetic so tick wrap after 49.7 days is harmless.
- Keep the draw callback free of `malloc`, `printf`/`snprintf`, file I/O, delays, `view_port_update()`, and `canvas_commit()`. It has the GUI thread's 2 KB stack.
- Protect state shared with the draw callback with a `FuriMutex`: update under the lock, release the lock, then call `view_port_update()`. Do not call viewport methods while holding another mutex (the SDK warns about lockup and uses a 2-tick acquisition timeout).
- If a frame is late, do not queue several redraws: the GUI draw flag coalesces them. Just update and request one frame.
- If you must consume a lot of CPU, yield for at least 2 ticks. In practice, blocking in `furi_message_queue_get()` until the next frame is the cleanest yield.

## 4. Canvas and drawing API performance

Public Canvas API (`gui/canvas.h`):

- Pixel/line/shape: `canvas_draw_dot()` (there is no `canvas_draw_pixel`), `canvas_draw_line()`, `canvas_draw_box()`, `canvas_draw_frame()`, `canvas_draw_rbox()`, `canvas_draw_rframe()`, `canvas_draw_circle()`, `canvas_draw_disc()`, `canvas_draw_triangle()`. Circle/disc take center `(x, y)` and radius.
- Text: `canvas_draw_str()`, `canvas_draw_str_aligned()`, `canvas_draw_glyph()`, `canvas_string_width()`, `canvas_glyph_width()`, `canvas_set_font()`, `canvas_set_font_direction()`, `canvas_set_custom_u8g2_font()`.
- Bitmaps: `canvas_draw_xbm()` (raw XBM bytes), `canvas_draw_bitmap()` (Flipper compressed icon data), `canvas_draw_icon()`, `canvas_draw_icon_ex()`, `canvas_draw_icon_animation()`, `canvas_set_bitmap_mode()`.
- State/buffer: `canvas_set_color()`, `canvas_invert_color()`, `canvas_clear()`, `canvas_reset()`, `canvas_commit()`, `canvas_get_buffer()`, `canvas_get_buffer_size()`, `canvas_width()`, `canvas_height()`. Orientation is chosen with `view_port_set_orientation()` on the fullscreen ViewPort; the canvas orientation setter is internal.

`canvas_draw_str(canvas, x, y, str)` uses `y` as the **text baseline**, not the top of the text. For top-left HUD placement use `canvas_draw_str_aligned(canvas, x, y, AlignLeft, AlignTop, str)`, or add the font ascent yourself. `canvas_reset()` clears the buffer and restores `ColorBlack` + `FontSecondary`; the GUI already calls it before your draw callback, so `canvas_clear()` in the callback is redundant.

| Font | u8g2 font | Height | Default leading | Typical use |
|---|---|---|---|---|
| `FontSecondary` | `u8g2_font_haxrcorp4089_tr` | 7 px | 11 px | HUD, labels, body text |
| `FontPrimary` | `u8g2_font_helvB08_tr` | 8 px | 12 px | Titles, emphasized text |
| `FontKeyboard` | `u8g2_font_profont11_mr` | 7 px | 11 px | Monospaced input (not game HUD) |
| `FontBigNumbers` | `u8g2_font_profont22_tn` | 15 px | 18 px | Score, big counters |

Performance notes:

- `canvas_clear()` is a 1024-byte `memset`; essentially free.
- Box/frame/line/circle/disc are u8g2 primitive loops, but they are scanline-oriented and much cheaper than bitmap blits. A HUD of a few boxes and short strings is normally in the low-millisecond range. [M]
- Text is rendered glyph-by-glyph, pixel-by-pixel. A 5x7 glyph is about 35 pixel operations; a 20-character string is several hundred to about a thousand. Redrawing a score or two is fine; redrawing dozens of long strings every frame is not. [M]
- `canvas_draw_xbm()` is the expensive call: the Flipper implementation loops each bit and calls `u8g2_DrawHVLine()` per pixel. Measured full-screen throughput was 39 FPS. Avoid full-screen XBM every frame, and avoid many small XBM sprites when a primitive or prebuilt buffer will do. [M]
- `canvas_draw_bitmap()` / `canvas_draw_icon()` decode compressed data and then use the same per-pixel bitmap path; they are convenient for static HUD icons, not for high-FPS blitting. [M]
- Fast path: build a 1024-byte page buffer yourself in the layout from section 2, then `memcpy(canvas_get_buffer(canvas), frame, 1024)` inside the draw callback. That avoids u8g2 per-pixel work. Keep the canvas in horizontal orientation; treat the buffer layout as an implementation detail and verify on the target. The community fast-blit benchmark reached about 194-222 FPS with this kind of approach. [M]
- Clipping: u8g2 clips to the 128x64 display, but `Canvas` exposes no sub-rectangle clip window. The GUI's frame offsets are for Window/Desktop layers; fullscreen games get the whole 128x64. Avoid negative coordinates and do not rely on a clip rectangle.
- `ColorXOR` is useful for one or two overlays but forces read-modify-write on every pixel; do not XOR large areas every frame.

## 5. Input hardware and latency

Buttons: Up, Down, Right, Left, OK, Back (`InputKeyUp`, `InputKeyDown`, `InputKeyRight`, `InputKeyLeft`, `InputKeyOk`, `InputKeyBack`; enum order is Up, Down, Right, Left, OK, Back). Input is event-driven, not polled by your app: a GPIO interrupt wakes the input service thread; the thread debounces and publishes events on `RECORD_INPUT_EVENTS`. The GUI service subscribes, queues events (8-entry queue), and the GUI thread dispatches them to the active ViewPort's input callback. ([input.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/input/input.c), [furi_hal_resources.h](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/targets/f7/furi_hal/furi_hal_resources.h), [gui.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/gui/gui.c))

Timing (kernel tick is 1000 Hz, so 1 tick = 1 ms):

| Event | When it fires | Timing |
|---|---|---|
| `InputTypePress` | After debounce on the press edge | About 4 ms after physical contact |
| `InputTypeRelease` | After debounce on release | About 4 ms after physical release |
| `InputTypeShort` | On release, before `Release`, only if released before the long threshold | Before 300 ms; emitted immediately before `Release` |
| `InputTypeLong` | While held, on the 2nd 150 ms press-timer callback | About 300 ms hold; asynchronous to release |
| `InputTypeRepeat` | While held, from the 3rd callback onward | About 450 ms, then every 150 ms |

Constants: `INPUT_DEBOUNCE_TICKS = 4`, `INPUT_PRESS_TICKS = 150`, `INPUT_LONG_PRESS_COUNTS = 2`. Once `Long` has fired, a later release produces `Release` but no `Short`. Events for one press share a hardware sequence counter. Direction keys are remapped by `view_port_set_orientation()`; left-hand mode (`FuriHalRtcFlagHandOrient`) swaps Up/Down and Left/Right. [H]

Delivery chain:

`GPIO edge -> input ISR -> input_srv debounce -> FuriPubSub -> GUI input queue (8) -> GUI thread -> view_port_input() -> app input callback -> app FuriMessageQueue -> app loop -> view_port_update() -> GUI draw -> canvas_commit() -> SPI`

The ViewPort input callback runs on the GUI thread. It must only enqueue: use `furi_message_queue_put(queue, &event, 0)` (zero timeout) and return. Do not block, allocate, draw, or wait on locks in it. If the app queue is full, dropping a redundant event is better than blocking the GUI thread. The same rule applies to the draw callback.

Latency estimate: about 4 ms debounce, sub-millisecond handoff when the GUI thread is idle, 0-33 ms waiting for the next frame boundary at 30 FPS, a few milliseconds for draw plus commit, plus the panel's own slow response. Expect roughly 10-50 ms from press to visible reaction; this is an estimate, not a measured figure. [L] For lowest latency, handle `Press` immediately when the queue wakes and request a redraw if the frame is already due; for most games, reacting on the next 33 ms tick is sufficient.

Controls recommendations:

- Use `Press`/`Release` (held state) for movement and for a jump that starts immediately. `Short` fires only on release and is wrong for jump-as-soon-as-pressed. `Repeat` is every 150 ms and is too slow for continuous movement; use it only for menus/list scrolling.
- Use `Press` for OK action; use `Short` for confirm/cancel menu actions. `Long` (300 ms) is a good "pause", "restart", or "exit" gesture because a quick tap cannot trigger it.
- Back is delivered to your ViewPort; the GUI does not automatically exit a fullscreen game on Back. During active gameplay, ignore Back or use it only to open a pause screen. Exit on `InputTypeLong` + `InputKeyBack` (300 ms), or on `Short` only from the pause/game-over menu. Never exit on `InputTypePress` + Back. After `Long`, no `Short` is generated, so exit will not double-fire on release.
- Multiple keys can be held; the GUI tracks ongoing keys and routes a press sequence to the ViewPort that received the first Press. Keep the same fullscreen ViewPort for the whole game so release events are not lost.
- Do not add software debounce or artificial key delays in the input callback; the input service already debounces. Put coyote time/jump buffering in game state, where it belongs.

## 6. Memory and CPU budget

| Resource | Value | Notes |
|---|---|---|
| MCU | STM32WB55RG, Cortex-M4F at 64 MHz plus Cortex-M0+ radio core | Single-precision FPU enabled; hard-float build (`-mfloat-abi=hard -mfpu=fpv4-sp-d16`) | [H] |
| Flash | 1024 KB, shared | |
| SRAM | 256 KB, shared between application and radio | FAPs are loaded into RAM from SD, reducing free heap | [H] |
| FAP stack default | 2048 bytes | Set `stack_size` in `application.fam`; current project uses `2 * 1024` | [H] |
| GUI thread stack | 2 KB | Your draw and input callbacks execute on this stack | [H] |
| Tick | 1000 Hz (1 ms) | `furi_get_tick()`, `furi_delay_until_tick()`, `furi_message_queue_get()` timeouts are in ticks | [H] |

- `application.fam` `stack_size` is the app's main-thread stack, default 2048 bytes ([appmanifest.py](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/scripts/fbt/appmanifest.py)). 2-4 KB is normally enough for a small game. Profile with the `top` and `free` CLI commands; a too-small stack crashes with overflow, a too-large one reduces heap. Callback stack usage is separate: because draw/input callbacks run on the 2 KB GUI stack, never put large arrays or deep call chains there.
- Allocate queues, timers, viewports, and entity arrays once at app start; free them once at exit. Do not `malloc` in per-frame, draw, input, or timer callbacks. Prefer static/global fixed-size arrays for game state and tables. [H]
- Float vs integer: the M4F does single-precision float in hardware and the build uses hard-float, but `double` is software-emulated. Prefer integer or fixed-point for game logic: milli-pixels (`int32_t`, 1 px = 1000 mp) and velocities in mp/ms, as in the existing `GameState`, avoid float-to-int conversion at draw time and make timing deterministic. Avoid variable division in inner loops; use shifts, tables, and precomputed values.
- RNG: `furi_hal_random_get()` returns a 32-bit hardware random value; `rand()` is implemented as `furi_hal_random_get() & RAND_MAX`, and `srand()` is a no-op. Each call touches the RNG peripheral and HSEM lock, so use it once to seed a cheap xorshift32/LFSR and keep the state in your game struct. [H]
- `furi_timer`: `furi_timer_start()` takes ticks; periodic callbacks run in the low-priority timer thread. Keep callbacks tiny: post a tick event to your queue with timeout 0 and return. A 10-12 FPS timer is fine (Asteroids uses 10 Hz); for 20-30 FPS, prefer the queue-timeout loop above. Timer starvation can delay `Long`/`Repeat` and even release handling, because `input.c` waits for the press timer to stop. [H]/[M]
- Keep the backlight on intentionally with notification messages: open `RECORD_NOTIFICATION`, send `sequence_display_backlight_enforce_on` at start and `sequence_display_backlight_enforce_auto` on every exit path. Add `"notification"` to manifest `requires` if using it. Direct `furi_hal_light_set(LightBacklight, ...)` writes are owned by the notification service, can be overwritten, and do not stop the dim timer. ([notification_messages.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/notification/notification_messages.c), [issue #3393](https://github.com/flipperdevices/flipperzero-firmware/issues/3393))
- Memory facts: FAPs are copied into RAM, so the FAP image itself reduces heap; only code/data sections count, not the whole file size. Keep sprite tables small and XBM/icon assets compact. [H]

## 7. Cheat sheet and known implementations

### Recommended numbers for a 128x64 2D game
| Item | Recommendation |
|---|---|
| Frame buffer | 128 x 64 x 1 bit = 1024 bytes; full-frame commit only |
| Coordinates | Origin top-left, x right, y down; fullscreen valid x 0..127, y 0..63; `canvas_draw_str` y is baseline |
| Colors | `ColorBlack` draws dark dots; `ColorWhite` clears; `ColorXOR` toggles |
| Frame target | 20-30 FPS; 33 ms (30 FPS) or 50 ms (20 FPS) tick. 10-12 FPS for slow puzzle/board games |
| Loop | Block on `furi_message_queue_get()` with timeout to next frame; no busy poll |
| Update/redraw | `view_port_update()` once per frame when dirty; never in draw/input callback |
| Frame budget | Draw callback under about 10 ms; total frame well under 33 ms; commit alone 2-3 ms |
| dt | From `furi_get_tick()`, clamp to 100 ms; fixed-point milli-pixels; never assume exact 33 ms |
| Backlight | `sequence_display_backlight_enforce_on` at start, `_auto` on exit |
| Exit gesture | Long Back (300 ms) from pause, or Short Back only in menus; ignore Back while playing |
| Input queue | 16 events x `sizeof(InputEvent)`; nonblocking put in callback |
| Input timing | Debounce about 4 ms; Long about 300 ms; Repeat about 150 ms after 450 ms |
| Fonts | `FontSecondary` (7 px) for HUD; `FontPrimary` (8 px) for headings; `FontBigNumbers` (15 px) for score |
| Sprites | 8x8 minimum, 12x12 to 16x16 typical player/enemy; 1-2 px outlines; 1 px about 0.25 mm |
| Stack / callbacks | App stack 2048-4096 bytes; draw/input callbacks share the 2 KB GUI stack |
| RNG | Seed xorshift32 once from `furi_hal_random_get()`; no per-frame hardware RNG |
| Avoid per frame | Full-screen `canvas_draw_xbm`, many compressed icons, `snprintf` with floats, `malloc`, blocking calls in callbacks |
| Fast path | Prebuilt 1024-byte page buffer + `memcpy` into `canvas_get_buffer()` |

### Real-world Flipper games and their observed approach

| App / source | Approach | Observed numbers |
|---|---|---|
| [flipper-asteroids](https://github.com/antirez/flipper-asteroids/blob/main/app.c) (antirez) | Periodic `FuriTimer`, 8-entry input queue, `view_port_update()` per tick, Short Back exits | **10 FPS** timer; comment says higher FPS does not make sense with screen latency |
| [FlipperZero Game Engine](https://github.com/jamisonderek/flipper-zero-tutorials/wiki/FlipperZero-Game-Engine-(Video-Game-Engine)) (Air Arkanoid, Air Labyrinth, Flip World) | Entity update/collision/event/render callbacks; `InputState` with pressed/held/released flags; optional FPS display | Default/recommended **30 FPS** target (Air Arkanoid sets 30) |
| [Game template](https://github.com/Ka3u6y6a/flipper-zero-game-template/blob/main/game.c) | Periodic timer posts a tick event to a queue; input callback posts events; `view_port_update()` each loop | **12 Hz** timer, 8-event queue |
| Mode 7 demo / [canvas fast-blit issue](https://github.com/flipperdevices/flipperzero-firmware/issues/3426) | App-side back buffers, direct draw; benchmarked custom blit | **60 FPS** target; `draw_xbm` alone dropped to about **45 FPS**; full-screen XBM 39 FPS; fast blit 194-222 FPS |
| Direct Draw debug app / [issue #3380](https://github.com/flipperdevices/flipperzero-firmware/issues/3380) | Direct GUI canvas, DWT cycle counter for FPS, yield per frame | Synthetic **60+ FPS**; a 60 Hz tick + ViewDispatcher app drew only about **20 FPS** |
| Firmware maintainer guidance (issue #3380) | Event-driven loops; leave OS 2+ ticks during CPU-heavy work | Physical display refresh "less than 20 fps" |

## 8. Confidence summary and sources

| Key claim | Confidence | Primary evidence |
|---|---|---|
| 128x64, 1-bit, 1.4 inch, ST7567/ST7565, SPI; init/contrast differs (ERC EV32, MGG EV28) | High | Official tech specs; `u8g2_glue.c`; panel datasheet |
| Panel is FSTN Positive, amber backlight, active area 31.97 x 16.93 mm (implied pitch ~0.25 x 0.265 mm); edge-lit LED via LP5562 | Medium | Schematic part + ERC12864-1-S7 family datasheet; teardown; `furi_hal_light.c` |
| 1024-byte framebuffer, page layout `buf[(y>>3)*128+x]`, bit `1<<(y&7)`; full-frame commit ~1048 bytes/2.1 ms; no double buffer, no partial API | High | `canvas.c`, `u8g2_glue.c`, `u8g2_ll_hvline.c`, SPI config; arithmetic |
| ViewPort draw/input callbacks on GUI thread; `view_port_update` sets coalescing draw flag; GUI stack 2 KB; app stack default 2048; FAP loaded into RAM | High | `view_port.c`, `gui.c`, GUI `application.fam`, `appmanifest.py`, `AppsOnSDCard.md` |
| Physical refresh <20 FPS; full-screen `canvas_draw_xbm` 39 FPS; custom blit 194-222 FPS; mode 7 60 to 45 FPS; 16 ms tick app ~20 FPS | Medium | Maintainer comment and community measurements in issues #3380, #3426; conditions vary |
| Input: 4 ms debounce; Long ~300 ms; Repeat ~450 ms then every 150 ms; Short before Release | High | `input.c`, `furi_hal_resources.h`, 1000 Hz tick |
| Press-to-visible latency roughly 10-50 ms | Low | Derived from debounce, frame quantization, draw, SPI, panel response; not measured here |
| Single-precision FPU enabled; float hardware, double software; `rand()` wraps hardware RNG | High | `site_scons/cc.scons`, startup, `furi_hal_random.c` |
| Backlight enforce on/auto via notification messages | High | `notification_messages.c`; issue #3393 |
| Real-world game FPS targets (10, 12, 30, 60) | High | Linked app source/wiki |

Primary sources (firmware links are `flipperdevices/flipperzero-firmware`, branch `dev`):
- Official: [tech specs](https://docs.flipper.net/zero/development/hardware/tech-specs), [schematics](https://docs.flipper.net/zero/development/hardware/schematic), [ERC12864-1-S7 datasheet](https://www.buydisplay.com/download/manual/ERC12864-1-S7_Series_Datasheet.pdf).
- GUI/display SDK: [canvas.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/gui/canvas.c), [canvas.h](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/gui/canvas.h), [view_port.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/gui/view_port.c), [gui.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/gui/gui.c), [u8g2_glue.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/lib/u8g2/u8g2_glue.c), [u8g2_ll_hvline.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/lib/u8g2/u8g2_ll_hvline.c).
- Input/OS: [input.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/input/input.c), [furi_hal_resources.h](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/targets/f7/furi_hal/furi_hal_resources.h), [furi_hal_spi_config.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/targets/f7/furi_hal/furi_hal_spi_config.c), [kernel.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/furi/core/kernel.c), [timer.h](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/furi/core/timer.h), [furi_hal_random.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/targets/f7/furi_hal/furi_hal_random.c).
- Build/memory/backlight: [appmanifest.py](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/scripts/fbt/appmanifest.py), [AppsOnSDCard.md](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/documentation/AppsOnSDCard.md), [cc.scons](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/site_scons/cc.scons), [notification_messages.c](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/applications/services/notification/notification_messages.c).
- Issues: [#3380](https://github.com/flipperdevices/flipperzero-firmware/issues/3380), [#3426](https://github.com/flipperdevices/flipperzero-firmware/issues/3426), [#3393](https://github.com/flipperdevices/flipperzero-firmware/issues/3393).
- Games: [flipper-asteroids](https://github.com/antirez/flipper-asteroids/blob/main/app.c), [Game Engine](https://github.com/jamisonderek/flipper-zero-tutorials/wiki/FlipperZero-Game-Engine-(Video-Game-Engine)), [game template](https://github.com/Ka3u6y6a/flipper-zero-game-template/blob/main/game.c).