#include "../device/survey.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CAPACITY (SURVEY_HEADER_SIZE + 32 * SURVEY_ROW_SIZE + SURVEY_END_SIZE)

typedef struct {
    uint8_t data[CAPACITY];
    size_t size;
    unsigned writes;
    unsigned syncs;
    unsigned visits;
    unsigned target_rows;
    unsigned short_write;
    unsigned failed_sync;
    uint32_t tick;
    bool open;
    bool radio;
    bool closed;
    bool verified;
    bool fail_create;
    bool fail_close;
    bool fail_verify;
    bool fail_space;
    bool fail_space_after_row;
    bool stall_sync;
    bool stall_request;
    bool stall_marker_sync;
    bool stall_verify;
    bool fail_radio;
    bool missing_band;
    bool flat;
    bool stall;
    bool space_low;
    bool space_too_low;
    bool receive_fail;
    bool invalid_reading;
    bool clock_reset;
    bool usb_transition;
    uint8_t battery;
} Fake;

static bool create(void* context) {
    Fake* f = context;
    if(f->fail_create) return false;
    assert(!f->open && !f->closed);
    f->open = true;
    return true;
}

static size_t write_data(void* context, const uint8_t* data, size_t size) {
    Fake* f = context;
    assert(f->open);
    if(++f->writes == f->short_write) size /= 2;
    assert(f->size + size <= CAPACITY);
    memcpy(f->data + f->size, data, size);
    f->size += size;
    return size;
}

static bool sync_data(void* context) {
    Fake* f = context;
    assert(f->open);
    f->syncs++;
    if(f->stall_sync && f->syncs == 2) f->tick += 10001;
    if(f->stall_marker_sync &&
       f->size == SURVEY_HEADER_SIZE + f->target_rows * SURVEY_ROW_SIZE + SURVEY_END_SIZE) {
        f->tick += 10001;
        f->stall_request = true;
    }
    return f->syncs != f->failed_sync;
}

static bool close_data(void* context) {
    Fake* f = context;
    assert(f->open && !f->radio);
    f->open = false;
    f->closed = true;
    return !f->fail_close;
}

static bool verify(void* context, uint64_t size, const uint8_t* tail, size_t tail_size) {
    Fake* f = context;
    assert(!f->open && f->closed);
    f->verified = true;
    if(f->stall_verify) {
        f->tick += 10001;
        f->stall_request = true;
    }
    return !f->fail_verify && f->size == size &&
           !memcmp(f->data + size - tail_size, tail, tail_size);
}

static bool free_space(void* context, uint64_t* available) {
    Fake* f = context;
    if(f->fail_space || (f->fail_space_after_row && f->visits >= SURVEY_VISITS)) return false;
    *available = f->space_too_low ? SURVEY_RESERVE - 1 :
                 f->space_low     ? SURVEY_RESERVE + SURVEY_ROW_SIZE - 1 :
                                    1000000;
    return true;
}

static bool radio_begin(void* context) {
    Fake* f = context;
    assert(!f->radio && f->open);
    f->radio = true;
    return !f->fail_radio;
}

static void radio_end(void* context) {
    Fake* f = context;
    assert(f->radio);
    f->radio = false;
}

static SurveyVisit visit(void* context, uint32_t frequency, int8_t* reading) {
    Fake* f = context;
    assert(f->radio);
    size_t index = f->visits % SURVEY_VISITS;
    assert(frequency == survey_frequency(index));
    f->visits++;
    f->tick += 3;
    if(f->stall && f->visits == 2) f->tick += 10001;
    if(f->clock_reset && f->visits == 2) f->tick = 0;
    if(f->missing_band && survey_band(index) == 1) return SurveyVisitTune;
    if(f->receive_fail && index == 1) return SurveyVisitReceive;
    if(f->invalid_reading && index == 2) return SurveyVisitOk;
    *reading = f->flat ? -90 : (int8_t)(-100 + (index + f->visits / SURVEY_VISITS) % 30);
    return SurveyVisitOk;
}

static uint32_t tick(void* context) {
    return ((Fake*)context)->tick;
}

static bool usb(void* context) {
    Fake* f = context;
    return f->usb_transition && f->visits >= 100;
}

static uint8_t battery(void* context) {
    return ((Fake*)context)->battery;
}

static SurveyStop stop_requested(void* context) {
    Fake* f = context;
    if(f->stall_request && f->visits >= SURVEY_VISITS) return SurveyStopStall;
    return f->visits >= f->target_rows * SURVEY_VISITS ? SurveyStopUser : SurveyContinue;
}

static void progress(void* context, const SurveyProgress* p) {
    Fake* f = context;
    assert(p->rows * SURVEY_VISITS == f->visits);
}

static SurveyResult run(Fake* f) {
    SurveyOps ops = {
        .context = f,
        .create = create,
        .write = write_data,
        .sync = sync_data,
        .close = close_data,
        .verify = verify,
        .free_space = free_space,
        .radio_begin = radio_begin,
        .radio_end = radio_end,
        .visit = visit,
        .tick = tick,
        .usb = usb,
        .battery = battery,
        .stop_requested = stop_requested,
        .progress = progress,
    };
    return survey_run(&ops, 1798290000);
}

static void
    check_complete(const Fake* f, const SurveyResult* result, uint32_t rows, SurveyStop reason) {
    assert(result->saved && result->stop == reason && result->progress.rows == rows);
    assert(result->failure == SurveyFailureNone);
    assert(f->closed && f->verified && !f->radio && !f->open);
    assert(f->size == SURVEY_HEADER_SIZE + rows * SURVEY_ROW_SIZE + SURVEY_END_SIZE);
    const uint8_t* end = f->data + f->size - SURVEY_END_SIZE;
    assert(!memcmp(end, "END1", 4) && end[4] == rows && end[8] == reason);
    uint32_t crc = survey_crc(0, f->data, f->size - 4);
    assert(end[12] == (uint8_t)crc && end[13] == (uint8_t)(crc >> 8));
    assert(end[14] == (uint8_t)(crc >> 16) && end[15] == (uint8_t)(crc >> 24));
}

static void test_grid(void) {
    assert(survey_frequency(0) == 300000000);
    assert(survey_frequency(73) == 347450000);
    assert(survey_frequency(74) == 348000000);
    assert(survey_frequency(75) == 387100000);
    assert(survey_frequency(193) == 463800000);
    assert(survey_frequency(194) == 779050000);
    assert(survey_frequency(423) == 927900000);
    assert(survey_frequency(424) == 0);
    for(size_t i = 1; i < SURVEY_VISITS; i++)
        assert(survey_frequency(i) > survey_frequency(i - 1));
    assert(survey_crc(0, (const uint8_t*)"123456789", 9) == 0xcbf43926);
}

static void test_button(void) {
    SurveyButton b = {0};
    assert(survey_button_press(&b, 0));
    assert(!survey_button_press(&b, 2000));
    assert(survey_button_hold(&b, 3000) == 0);
    assert(!survey_button_release(&b, 3000));
    assert(!survey_button_press(&b, 4000));
    assert(survey_button_hold(&b, 4199) == 199);
    assert(!survey_button_release(&b, 4199));
    assert(survey_button_hold(&b, 5000) == 0);
    assert(!survey_button_press(&b, UINT32_MAX - 200));
    assert(!survey_button_press(&b, 10));
    assert(survey_button_hold(&b, 999) == SURVEY_HOLD_MS);
    assert(survey_button_release(&b, 999));
    assert(!survey_button_press(&b, 2000));
    assert(survey_button_hold(&b, 3190) == 1190);
    assert(survey_button_release(&b, 3210));
    assert(survey_button_hold(&b, 3250) == 0);

    bool back_down = false;
    assert(!survey_back_event(&back_down, true, false));
    assert(!survey_back_event(&back_down, true, true));
    assert(!survey_back_event(&back_down, false, false));
    assert(!survey_back_event(&back_down, false, true));
    assert(!survey_back_event(&back_down, true, false));
    assert(!survey_back_event(&back_down, true, true));
    assert(survey_back_event(&back_down, true, false));
    assert(!survey_back_event(&back_down, true, false));
}

static void test_file_limit(void) {
    assert(SURVEY_MAX_BYTES == 536870912u);
    uint32_t max_rows =
        (SURVEY_MAX_BYTES - SURVEY_HEADER_SIZE - SURVEY_END_SIZE) / SURVEY_ROW_SIZE;
    assert(survey_can_append_row(max_rows - 1));
    assert(!survey_can_append_row(max_rows));
    assert(!survey_can_append_row(UINT32_MAX));
    assert(SURVEY_HEADER_SIZE + max_rows * SURVEY_ROW_SIZE + SURVEY_END_SIZE <= SURVEY_MAX_BYTES);
    assert(
        SURVEY_HEADER_SIZE + (max_rows + 1) * SURVEY_ROW_SIZE + SURVEY_END_SIZE >
        SURVEY_MAX_BYTES);
}

static void test_quality(void) {
    SurveyProgress progress = {.rows = 40, .full_rows = 20, .valid = {2850, 4522, 8740}};
    assert(survey_quality(&progress) == SurveyUsable);
    progress.valid[2]--;
    assert(survey_quality(&progress) == SurveyLimited);
    progress.valid[2]++;
    progress.full_rows--;
    assert(survey_quality(&progress) == SurveyLimited);
    progress.full_rows++;
    progress.long_gap = true;
    assert(survey_quality(&progress) == SurveyLimited);
    progress = (SurveyProgress){.rows = 1};
    assert(survey_quality(&progress) == SurveyInvalid);
}

static void test_faults(void) {
    Fake f = {.target_rows = 24, .battery = 80, .missing_band = true};
    SurveyResult r = run(&f);
    check_complete(&f, &r, 2, SurveyStopRadio);
    assert(r.progress.radio_fault && r.quality == SurveyLimited);
    assert(f.data[32 + 19] == SurveyVisitTune && f.data[32 + 20 + 75] == 128);

    f = (Fake){.target_rows = 24, .battery = 10};
    r = run(&f);
    check_complete(&f, &r, 0, SurveyStopBattery);
    assert(r.quality == SurveyInvalid);

    f = (Fake){.target_rows = 24, .battery = 80, .space_low = true};
    r = run(&f);
    check_complete(&f, &r, 0, SurveyStopSpace);

    f = (Fake){.target_rows = 24, .battery = 80, .space_too_low = true};
    r = run(&f);
    assert(!r.saved && r.stop == SurveyStopSpace && !f.closed && f.size == 0);

    f = (Fake){.target_rows = 24, .battery = 80, .fail_radio = true};
    r = run(&f);
    check_complete(&f, &r, 0, SurveyStopRadio);
    assert(r.progress.radio_fault);

    f = (Fake){.target_rows = 24, .battery = 80, .short_write = 3};
    r = run(&f);
    assert(!r.saved && r.progress.rows == 1 && f.closed && !f.verified);
    assert(f.size == SURVEY_HEADER_SIZE + SURVEY_ROW_SIZE + SURVEY_ROW_SIZE / 2);

    f = (Fake){.target_rows = 2, .battery = 80, .short_write = 1};
    r = run(&f);
    assert(!r.saved && f.closed && !f.radio && f.size == SURVEY_HEADER_SIZE / 2);

    f = (Fake){.target_rows = 2, .battery = 80, .short_write = 4};
    r = run(&f);
    assert(!r.saved && r.progress.rows == 2 && f.closed && !f.verified);
    assert(f.size == SURVEY_HEADER_SIZE + 2 * SURVEY_ROW_SIZE + SURVEY_END_SIZE / 2);

    f = (Fake){.target_rows = 2, .battery = 80, .short_write = 2, .stall_request = true};
    r = run(&f);
    assert(!r.saved && r.stop == SurveyContinue && r.failure == SurveyFailureWriteClose);
    assert(f.closed && !f.verified && f.size == SURVEY_HEADER_SIZE + SURVEY_ROW_SIZE / 2);

    f = (Fake){.target_rows = 2, .battery = 80, .failed_sync = 2, .stall_request = true};
    r = run(&f);
    assert(!r.saved && r.stop == SurveyContinue && r.failure == SurveyFailureWriteClose);
    assert(f.closed && !f.verified && f.size == SURVEY_HEADER_SIZE + SURVEY_ROW_SIZE);

    f = (Fake){.target_rows = 2, .battery = 80, .failed_sync = 4};
    r = run(&f);
    assert(!r.saved && f.closed && !f.verified);
    assert(f.size == SURVEY_HEADER_SIZE + 2 * SURVEY_ROW_SIZE + SURVEY_END_SIZE);

    f = (Fake){.target_rows = 2, .battery = 80, .stall_marker_sync = true};
    r = run(&f);
    check_complete(&f, &r, 2, SurveyStopUser);
    assert(f.stall_request && r.failure == SurveyFailureNone);

    f = (Fake){.target_rows = 2, .battery = 80, .stall_verify = true};
    r = run(&f);
    check_complete(&f, &r, 2, SurveyStopUser);
    assert(f.stall_request && r.failure == SurveyFailureNone);

    f = (Fake){.target_rows = 2, .battery = 80, .fail_close = true};
    r = run(&f);
    assert(!r.saved && f.closed && !f.verified);

    f = (Fake){.target_rows = 2, .battery = 80, .fail_verify = true};
    r = run(&f);
    assert(!r.saved && f.closed && f.verified && r.failure == SurveyFailureVerify);

    f = (Fake){.target_rows = 2, .battery = 80, .fail_create = true};
    r = run(&f);
    assert(!r.saved && !f.closed && f.size == 0);

    f = (Fake){.target_rows = 2, .battery = 80, .fail_space = true};
    r = run(&f);
    assert(!r.saved && !f.closed && f.size == 0);

    f = (Fake){.target_rows = 24, .battery = 80, .fail_space_after_row = true};
    r = run(&f);
    assert(!r.saved && r.progress.rows == 1 && f.closed && !f.verified && !f.radio);
    assert(f.size == SURVEY_HEADER_SIZE + SURVEY_ROW_SIZE);

    f = (Fake){.target_rows = 24, .battery = 80, .stall = true};
    r = run(&f);
    check_complete(&f, &r, 1, SurveyStopStall);
    assert(r.progress.long_gap && r.quality == SurveyLimited);
    assert(r.progress.worker_stalled && !r.progress.radio_fault);

    f = (Fake){.target_rows = 24, .battery = 80, .stall_sync = true};
    r = run(&f);
    check_complete(&f, &r, 1, SurveyStopStall);
    assert(!r.progress.long_gap && r.progress.worker_stalled && !r.progress.radio_fault);

    f = (Fake){.target_rows = 24, .battery = 80, .stall_request = true};
    r = run(&f);
    check_complete(&f, &r, 1, SurveyStopStall);
    assert(r.progress.worker_stalled && !r.progress.radio_fault);

    f = (Fake){.target_rows = 24, .battery = 80, .tick = 1000, .clock_reset = true};
    r = run(&f);
    assert(!r.saved && r.quality == SurveyInvalid && f.closed);

    f = (Fake){.target_rows = 24, .battery = 80, .receive_fail = true, .invalid_reading = true};
    r = run(&f);
    assert(r.saved && r.quality == SurveyLimited);
    assert(f.data[32 + 19] == (SurveyVisitReceive | SurveyVisitReading));
    assert(f.data[32 + 21] == 128 && f.data[32 + 22] == 128);

    f = (Fake){.target_rows = 24, .battery = 80, .tick = UINT32_MAX - 100};
    r = run(&f);
    check_complete(&f, &r, 24, SurveyStopUser);
    assert(r.quality == SurveyUsable);

    f = (Fake){.target_rows = 24, .battery = 80, .flat = true};
    r = run(&f);
    assert(r.progress.flat_band && r.progress.identical);
}

int main(int argc, char* argv[]) {
#ifdef BANDSURVEY_TEST_ABORT_BEFORE_MARKER
    Fake aborted = {.target_rows = 24, .battery = 80};
    SurveyResult interrupted = run(&aborted);
    assert(!interrupted.saved && interrupted.progress.rows == 1 && aborted.closed);
    assert(interrupted.failure == SurveyFailureTest);
    assert(!aborted.verified && !aborted.radio);
    assert(aborted.size == SURVEY_HEADER_SIZE + SURVEY_ROW_SIZE);
    if(argc == 2) {
        FILE* output = fopen(argv[1], "wbx");
        assert(output);
        assert(fwrite(aborted.data, 1, aborted.size, output) == aborted.size);
        assert(!fclose(output));
    }
    puts("controlled interruption test passed");
    return 0;
#endif
    test_grid();
    test_button();
    test_file_limit();
    test_quality();
    test_faults();
    Fake f = {.target_rows = 24, .battery = 80, .usb_transition = true, .tick = 100};
    SurveyResult result = run(&f);
    check_complete(&f, &result, 24, SurveyStopUser);
    assert(result.quality == SurveyUsable && result.progress.full_rows == 24);
    assert(result.progress.valid[0] == 1800 && result.progress.valid[1] == 2856);
    assert(result.progress.valid[2] == 5520);
    assert(f.data[32 + 16] == 0 && f.data[32 + 18] == 1);
    assert(f.data[32 + SURVEY_ROW_SIZE + 16] == 1 && f.data[32 + SURVEY_ROW_SIZE + 18] == 0);
    if(argc == 2) {
        FILE* output = fopen(argv[1], "wbx");
        assert(output);
        assert(fwrite(f.data, 1, f.size, output) == f.size);
        assert(!fclose(output));
    }
    puts("recorder tests passed");
    return 0;
}
