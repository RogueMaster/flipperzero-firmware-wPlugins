#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../mp3_decoder.h"
#include "../playlist.h"

static void test_filename_filter(void) {
    assert(playlist_is_mp3_filename("song.mp3"));
    assert(playlist_is_mp3_filename("TRACK01.MP3"));
    assert(playlist_is_mp3_filename("My Mix.Mp3"));
    assert(!playlist_is_mp3_filename(".hidden.mp3"));
    assert(!playlist_is_mp3_filename("._macOS.mp3"));
    assert(!playlist_is_mp3_filename(".mp3"));
    assert(!playlist_is_mp3_filename("notes.txt"));
    assert(!playlist_is_mp3_filename("song.mp3.bak"));
    assert(!playlist_is_mp3_filename(""));
    assert(!playlist_is_mp3_filename(NULL));
    printf("[PASS] test_filename_filter\n");
}

static void test_sort_and_paths(void) {
    Playlist pl;
    playlist_init(&pl, 42);
    playlist_set_dir(&pl, "/ext/music/");
    assert(strcmp(pl.base_dir, "/ext/music") == 0);

    assert(playlist_add_track(&pl, "zebra.mp3"));
    assert(playlist_add_track(&pl, "Alpha.MP3"));
    assert(playlist_add_track(&pl, "middle.mp3"));
    assert(!playlist_add_track(&pl, "ignore.wav"));
    playlist_sort(&pl);

    assert(pl.count == 3);
    assert(strcmp(pl.names[0], "Alpha.MP3") == 0);
    assert(strcmp(pl.names[1], "middle.mp3") == 0);
    assert(strcmp(pl.names[2], "zebra.mp3") == 0);

    char full[MP3_MAX_PATH_LEN];
    assert(playlist_get_full_path(&pl, 1, full, sizeof(full)));
    assert(strcmp(full, "/ext/music/middle.mp3") == 0);

    playlist_free(&pl);
    printf("[PASS] test_sort_and_paths\n");
}

static void test_repeat_modes(void) {
    Playlist pl;
    playlist_init(&pl, 7);
    playlist_add_track(&pl, "a.mp3");
    playlist_add_track(&pl, "b.mp3");
    playlist_add_track(&pl, "c.mp3");
    playlist_sort(&pl);

    uint16_t idx = 0;
    pl.repeat_mode = RepeatModeOff;
    assert(playlist_select_track(&pl, 0));
    assert(playlist_next(&pl, true, &idx) && idx == 1);
    assert(playlist_next(&pl, true, &idx) && idx == 2);
    assert(!playlist_next(&pl, true, &idx)); /* stops at end */

    /* Manual next wraps even in RepeatModeOff */
    assert(playlist_next(&pl, false, &idx) && idx == 0);

    pl.repeat_mode = RepeatModeAll;
    assert(playlist_select_track(&pl, 2));
    assert(playlist_next(&pl, true, &idx) && idx == 0);

    pl.repeat_mode = RepeatModeOne;
    assert(playlist_select_track(&pl, 1));
    assert(playlist_next(&pl, true, &idx) && idx == 1);  /* auto repeats same */
    assert(playlist_next(&pl, false, &idx) && idx == 2); /* manual next advances */

    assert(playlist_prev(&pl, &idx) && idx == 1);
    assert(playlist_prev(&pl, &idx) && idx == 0);
    assert(playlist_prev(&pl, &idx) && idx == 2); /* wraps backwards */

    playlist_free(&pl);
    printf("[PASS] test_repeat_modes\n");
}

static void test_shuffle_permutation(void) {
    Playlist pl;
    playlist_init(&pl, 0xCAFEBABEU);
    char name[32];
    for(int i = 0; i < 16; i++) {
        snprintf(name, sizeof(name), "track_%02d.mp3", i);
        assert(playlist_add_track(&pl, name));
    }
    playlist_sort(&pl);
    assert(playlist_select_track(&pl, 5));

    playlist_set_shuffle(&pl, true);
    assert(pl.shuffle_order[0] == 5); /* current track pinned at position 0 */
    assert(pl.shuffle_pos == 0);

    int seen[16] = {0};
    seen[pl.current_index] = 1;
    pl.repeat_mode = RepeatModeOff;

    uint16_t idx = 0;
    for(int step = 1; step < 16; step++) {
        assert(playlist_next(&pl, true, &idx));
        assert(idx < 16);
        assert(!seen[idx]); /* every track visited exactly once */
        seen[idx] = 1;
    }
    assert(!playlist_next(&pl, true, &idx)); /* stops cleanly at end of shuffle round */

    /* RepeatAll starts a new round without immediately repeating previous tail */
    uint16_t last = pl.current_index;
    pl.repeat_mode = RepeatModeAll;
    assert(playlist_next(&pl, true, &idx));
    assert(idx != last);

    playlist_free(&pl);
    printf("[PASS] test_shuffle_permutation\n");
}

static void test_cursor_scroll(void) {
    Playlist pl;
    playlist_init(&pl, 1);
    char name[32];
    for(int i = 0; i < 10; i++) {
        snprintf(name, sizeof(name), "t%d.mp3", i);
        playlist_add_track(&pl, name);
    }
    playlist_sort(&pl);
    assert(pl.cursor == 0 && pl.scroll_offset == 0);

    playlist_move_cursor(&pl, -1); /* wrap to end */
    assert(pl.cursor == 9);
    assert(pl.scroll_offset == 5);

    playlist_move_cursor(&pl, 1); /* wrap to top */
    assert(pl.cursor == 0);
    assert(pl.scroll_offset == 0);

    playlist_free(&pl);
    printf("[PASS] test_cursor_scroll\n");
}

static void test_id3v2_parser(void) {
    uint8_t not_id3[10] = {0xFF, 0xFB, 0x90, 0x64, 0, 0, 0, 0, 0, 0};
    assert(mp3_parse_id3v2_size(not_id3) == 0);

    /* Syncsafe size 0x00000201 = 257 -> total 267 */
    uint8_t id3_basic[10] = {'I', 'D', '3', 3, 0, 0x00, 0x00, 0x00, 0x02, 0x01};
    assert(mp3_parse_id3v2_size(id3_basic) == 267);

    /* With footer flag 0x10 -> +10 bytes = 277 */
    uint8_t id3_footer[10] = {'I', 'D', '3', 4, 0, 0x10, 0x00, 0x00, 0x02, 0x01};
    assert(mp3_parse_id3v2_size(id3_footer) == 277);

    /* Invalid MSB in syncsafe byte */
    uint8_t id3_bad[10] = {'I', 'D', '3', 3, 0, 0, 0x80, 0, 0, 1};
    assert(mp3_parse_id3v2_size(id3_bad) == 0);

    printf("[PASS] test_id3v2_parser\n");
}

static void test_vbr_duration_parser(void) {
    /* MPEG-1 Layer III, 44100 Hz (sr_idx=0), Stereo (channel_mode=0) -> Xing at offset 36 */
    uint8_t xing[64];
    memset(xing, 0, sizeof(xing));
    xing[0] = 0xFF;
    xing[1] = 0xFB; /* MPEG-1, Layer III */
    xing[2] = 0x90; /* 44100 Hz */
    xing[3] = 0x00; /* Stereo */
    memcpy(xing + 36, "Xing", 4);
    xing[43] = 0x01; /* FRAMES_FLAG */
    /* 3829 frames * 1152 / 44100 = 100 seconds */
    xing[44] = 0x00;
    xing[45] = 0x00;
    xing[46] = 0x0E;
    xing[47] = 0xF5;
    assert(mp3_parse_vbr_duration_sec(xing, sizeof(xing)) == 100);

    /* Info tag (CBR LAME header) with same frame count */
    memcpy(xing + 36, "Info", 4);
    assert(mp3_parse_vbr_duration_sec(xing, sizeof(xing)) == 100);

    /* VBRI header at offset 36, frames at offset 50 */
    uint8_t vbri[64];
    memset(vbri, 0, sizeof(vbri));
    vbri[0] = 0xFF;
    vbri[1] = 0xFB;
    vbri[2] = 0x90;
    vbri[3] = 0x00;
    memcpy(vbri + 36, "VBRI", 4);
    vbri[50] = 0x00;
    vbri[51] = 0x00;
    vbri[52] = 0x0E;
    vbri[53] = 0xF5;
    assert(mp3_parse_vbr_duration_sec(vbri, sizeof(vbri)) == 100);

    /* Invalid header */
    uint8_t bad[64];
    memset(bad, 0, sizeof(bad));
    assert(mp3_parse_vbr_duration_sec(bad, sizeof(bad)) == 0);

    printf("[PASS] test_vbr_duration_parser\n");
}

static void test_pwm_and_resampler(void) {
    /* Soft-clip monotonicity and rail-safe bounds check [24..999] */
    assert(mp3_sample_to_pwm(0, 100) == MP3_PWM_MID);
    assert(mp3_sample_to_pwm(32767, 0) == MP3_PWM_MID);
    assert(mp3_sample_to_pwm(32767, 100) <= 999);
    assert(mp3_sample_to_pwm(-32768, 100) >= 24);
    assert(mp3_sample_to_pwm(4000, 50) < mp3_sample_to_pwm(4000, 100));
    assert(mp3_sample_to_pwm(4000, 100) < mp3_sample_to_pwm(16000, 100));
    assert(mp3_sample_to_pwm(16000, 100) < mp3_sample_to_pwm(32767, 100));

    /* Downsample 44,100 Hz stereo -> 15,625 Hz mono (boxcar AA + HPF) */
    PcmResampler rs;
    pcm_resampler_init(&rs, MP3_AUDIO_SAMPLE_RATE);
    pcm_resampler_set_rate(&rs, 44100);

    int16_t stereo[1152 * 2];
    for(int i = 0; i < 1152; i++) {
        stereo[i * 2] = 10000;
        stereo[i * 2 + 1] = 10000;
    }
    uint16_t out[1024];
    uint32_t consumed = 0;
    uint32_t produced = pcm_resampler_process(&rs, stereo, 1152, 2, 100, out, 1024, &consumed);
    assert(consumed == 1152);
    /* Expected: 1152 * 15625 / 44100 ≈ 408 samples */
    assert(produced >= 400 && produced <= 415);
    /* HPF must attenuate constant DC down close to MP3_PWM_MID by end of frame */
    assert(abs((int)out[produced - 1] - (int)MP3_PWM_MID) < 4);

    /* Peak limiter check: loud 1 kHz-ish alternating burst stays well within rail margins */
    pcm_resampler_reset(&rs);
    int16_t burst[512];
    for(int i = 0; i < 512; i++) {
        burst[i] = ((i / 20) & 1) ? 30000 : -30000;
    }
    uint32_t b_consumed = 0;
    uint32_t b_out = pcm_resampler_process(&rs, burst, 512, 1, 100, out, 1024, &b_consumed);
    assert(b_out > 0);
    for(uint32_t i = 0; i < b_out; i++) {
        assert(out[i] >= 24 && out[i] <= 999);
    }
    assert(rs.limiter_env > 20000);

    /* Upsample 8,000 Hz mono -> 15,625 Hz mono across small 64-sample output chunks */
    pcm_resampler_init(&rs, MP3_AUDIO_SAMPLE_RATE);
    pcm_resampler_set_rate(&rs, 8000);
    int16_t mono[576];
    for(int i = 0; i < 576; i++) {
        mono[i] = (int16_t)((i % 32) * 500 - 8000);
    }
    uint32_t total_out = 0;
    uint32_t offset = 0;
    while(offset < 576) {
        uint16_t chunk[64];
        uint32_t c = 0;
        uint32_t n = pcm_resampler_process(&rs, mono + offset, 576 - offset, 1, 80, chunk, 64, &c);
        assert(n > 0 && c > 0);
        offset += c;
        total_out += n;
    }
    /* Expected: 576 * 15625 / 8000 = 1125 samples */
    assert(total_out >= 1120 && total_out <= 1130);

    printf("[PASS] test_pwm_and_resampler\n");
}

int main(void) {
    test_filename_filter();
    test_sort_and_paths();
    test_repeat_modes();
    test_shuffle_permutation();
    test_cursor_scroll();
    test_id3v2_parser();
    test_vbr_duration_parser();
    test_pwm_and_resampler();
    printf("All tests passed!\n");
    return 0;
}
