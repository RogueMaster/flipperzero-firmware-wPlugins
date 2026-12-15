#include "boar_air_mock.h"
#include "../boar_air.c"

static void input(BoarAir* air, InputKey key, InputType type) {
    boar_air_input(air, &(InputEvent){key, type});
}
static void step(BoarAir* air, unsigned ms, int level) {
    tick += ms;
    rssi = level;
    assert(boar_air_poll(air));
}
static void assert_log(const BoarAir* air, uint32_t frequency, int rssi, bool automatic) {
    assert(air->log_count && air->log_valid);
    assert(!strcmp(air->log_entry.timestamp, "2026-11-29 19:32:21"));
    assert(air->log_entry.channel.frequency == frequency && air->log_entry.channel.wide);
    assert(air->log_entry.rssi == rssi && air->log_entry.automatic == automatic);
}

static void verify_filters(void) {
    BoarAir filtered = {0};
    boar_air_init(&filtered);
    assert(log_append(433920000, -71, false, true));
    assert(log_append(868350000, -68, false, true));
    assert(log_append(433920000, -61, true, true));
    boar_air_open(&filtered, BoarAirLog);
    input(&filtered, InputKeyOk, InputTypeLong);
    assert(filtered.log_frequency == 433920000);
    input(&filtered, InputKeyUp, InputTypeShort);
    assert_log(&filtered, 433920000, -71, false);
    input(&filtered, InputKeyDown, InputTypeShort);
    assert_log(&filtered, 433920000, -61, true);
    input(&filtered, InputKeyOk, InputTypeShort);
    assert(filtered.view == BoarAirRf && tuned == 433920000);
    input(&filtered, InputKeyUp, InputTypeLong);
    input(&filtered, InputKeyRight, InputTypeShort);
    assert(filtered.rf_gate_dbm == -80);
    step(&filtered, 80, -84);
    assert(!filtered.rf_signal);
    input(&filtered, InputKeyOk, InputTypeShort);
    tick += 80;
    boar_air_poll(&filtered);
    assert(filtered.rf_signal);
    assert(!boar_air_back(&filtered));
    assert(!boar_air_back(&filtered) && filtered.view == BoarAirLog);
    input(&filtered, InputKeyOk, InputTypeLong);
    input(&filtered, InputKeyUp, InputTypeShort);
    assert_log(&filtered, 868350000, -68, false);
    boar_air_save_settings(&filtered);

    BoarAir reloaded = {0};
    boar_air_init(&reloaded);
    boar_air_open(&reloaded, BoarAirLog);
    assert(reloaded.rf_gate_open_mode && reloaded.rf_gate_dbm == -80);
    remove(BOAR_LOG_PATH);
    remove(BOAR_GATE_PATH);
    remove(BOAR_SETTINGS_PATH);
}

int main(void) {
    verify_filters();
    remove(BOAR_LOG_PATH);
    remove("favorite-0.v1");
    BoarAir air = {0};
    boar_air_init(&air);
    boar_air_open(&air, BoarAirRf);
    assert(radio_started && radio_rx && tuned == 433920000);
    assert(!boar_air_poll(&air));
    input(&air, InputKeyUp, InputTypeShort);
    assert(tuned == 868350000);
    input(&air, InputKeyRight, InputTypeShort);
    assert(tuned == 868375000);
    input(&air, InputKeyDown, InputTypeShort);
    assert(tuned == 868350000);
    input(&air, InputKeyDown, InputTypeShort);
    assert(tuned == 433920000);
    assert(adjacent_preset(928000000, true) == 315000000);
    assert(adjacent_preset(300000000, false) == 915000000);
    assert(adjacent_preset(868349999, true) == 868350000);
    input(&air, InputKeyRight, InputTypeShort);
    assert(tuned == 433945000);
    input(&air, InputKeyUp, InputTypeLong);
    input(&air, InputKeyUp, InputTypeShort);
    assert(!boar_air_back(&air));
    assert(air.channel.wide);
    assert(air.audio == BoarAudioRssi && speaker_owned);
    step(&air, 80, -105);
    const float weak_tone = tone;
    tick += 80;
    assert(!boar_air_poll(&air) && tone == weak_tone);
    step(&air, 80, -60);
    assert(weak_tone == 0 && tone > 0 && air.rf_signal);
    input(&air, InputKeyOk, InputTypeShort);
    assert(air.audio == BoarAudioOok && speaker_owned && async_rx && tone == 0);
    step(&air, 80, -88);
    assert(async_rx && air.rf_signal);
    step(&air, 80, -90);
    assert(!async_rx && !mirror && radio_rx && !air.rf_signal);
    step(&air, 80, -88);
    assert(!async_rx && !air.rf_signal);
    step(&air, 80, -85);
    assert(async_rx && mirror);
    input(&air, InputKeyLeft, InputTypeLong);
    assert(air.audio == BoarAudioOok && !async_rx && !mirror && tuned == 433920000);
    step(&air, 80, -60);
    assert(async_rx && mirror);
    input(&air, InputKeyRight, InputTypeRepeat);
    assert(tuned == 433945000);
    input(&air, InputKeyOk, InputTypeShort);
    assert(air.audio == BoarAudioOff && radio_rx && !speaker_owned);
    input(&air, InputKeyOk, InputTypeShort);
    step(&air, 80, -82);
    input(&air, InputKeyDown, InputTypeLong);
    assert(!strcmp(air.status, "Reading logged"));
    input(&air, InputKeyOk, InputTypeLong);
    assert(!strcmp(air.status, "Favorite saved"));
    boar_air_stop(&air);
    assert(!speaker_owned && !mirror && !async_rx);
    boar_air_open(&air, BoarAirScan);
    assert(tuned == 315000000 && !air.scan_log);
    input(&air, InputKeyOk, InputTypeShort);
    assert(air.view == BoarAirScan && !strcmp(air.status, "No hit to open"));
    input(&air, InputKeyOk, InputTypeLong);
    step(&air, 120, -62);
    assert(air.scan_hits == 1 && air.last_hit.frequency == 315000000 && tuned == 390000000);
    assert(speaker_owned && tone == 950 && boar_air_wait(&air) == 65);
    tick += 65;
    assert(!boar_air_poll(&air) && !speaker_owned && tone == 0);
    step(&air, 55, -95);
    for(unsigned i = 1; i < 5; ++i)
        step(&air, 120, -95);
    step(&air, 120, -65);
    assert(air.scan_hits == 1);
    // Changing the logging setting must not turn a signal that is still high into a new hit.
    input(&air, InputKeyOk, InputTypeLong);
    input(&air, InputKeyOk, InputTypeLong);
    for(unsigned i = 0; i < 5; ++i)
        step(&air, 120, -100);
    step(&air, 120, -62);
    assert(air.scan_hits == 1 && !speaker_owned);
    input(&air, InputKeyRight, InputTypeShort);
    assert(air.scan_source == BoarScanFavorites && air.scan_count == 1 && tuned == 433945000);
    tick += 120;
    rssi = -95;
    assert(!boar_air_poll(&air));
    assert(air.scan_hits == 0 && tuned == 433945000);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanDefault && air.scan_count == 6 && tuned == 315000000);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanBand779 && air.scan_count == 597 && tuned == 779000000);
    for(size_t index = 1; index < air.scan_count; ++index) {
        step(&air, 120, -95);
        assert(tuned == 779000000 + index * BoarScanStepHz);
    }
    input(&air, InputKeyOk, InputTypeLong);
    assert(!air.scan_log);
    step(&air, 120, -65);
    assert(air.scan_hits == 1 && air.last_hit.frequency == 928000000 && tuned == 779000000);
    step(&air, 120, -95);
    assert(air.scan_index == 1 && tuned == 779250000);
    input(&air, InputKeyOk, InputTypeLong);
    assert(air.scan_log);
    input(&air, InputKeyOk, InputTypeShort);
    assert(air.view == BoarAirRf && tuned == 928000000 && air.channel.wide);
    assert(air.audio == BoarAudioRssi && speaker_owned && tone == 0);
    assert(!boar_air_back(&air));
    assert(air.view == BoarAirScan && air.scan_source == BoarScanBand779 && tuned == 779250000);
    assert(air.scan_index == 1 && air.scan_log && air.scan_hits == 1);
    assert(air.last_hit.frequency == 928000000);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanBand387 && air.scan_count == 309 && tuned == 387000000);
    input(&air, InputKeyLeft, InputTypeShort);
    assert(air.scan_source == BoarScanBand300 && air.scan_count == 193 && tuned == 300000000);
    boar_air_stop(&air);
    assert(!radio_started && !radio_rx && air.channel.frequency == 928000000 && air.channel.wide);
    boar_air_open(&air, BoarAirScan);
    assert(air.scan_source == BoarScanBand300 && tuned == 300000000);
    assert(!air.scan_log && air.scan_index == 0 && air.scan_hits == 0);
    boar_air_stop(&air);
    boar_air_open(&air, BoarAirLog);
    assert_log(&air, 315000000, -62, true);
    input(&air, InputKeyUp, InputTypeShort);
    assert_log(&air, 433945000, -82, false);
    input(&air, InputKeyOk, InputTypeShort);
    assert(air.view == BoarAirRf && tuned == 433945000 && air.channel.wide);
    step(&air, 80, -63);
    input(&air, InputKeyDown, InputTypeLong);
    assert(!boar_air_back(&air));
    assert(air.view == BoarAirLog && air.log_index == 2 && air.log_count == 3);
    assert_log(&air, 433945000, -82, false);
    input(&air, InputKeyDown, InputTypeShort);
    assert(air.log_index == 1);
    assert_log(&air, 315000000, -62, true);
    input(&air, InputKeyDown, InputTypeShort);
    assert(air.log_index == 0);
    assert_log(&air, 433945000, -63, false);
    FILE* log = fopen(BOAR_LOG_PATH, "ab");
    assert(log);
    assert(fputs("2026-11-29 19:32:21,4339X5000,-063,M,W\n", log) >= 0);
    assert(fputs("partial", log) >= 0);
    assert(fclose(log) == 0);
    boar_air_open(&air, BoarAirLog);
    assert(air.log_count && !air.log_valid && !strcmp(air.status, "Invalid log entry"));
    input(&air, InputKeyOk, InputTypeShort);
    assert(air.view == BoarAirLog);
    input(&air, InputKeyUp, InputTypeShort);
    assert_log(&air, 433945000, -63, false);
    while(air.log_index + 1 < air.log_count)
        input(&air, InputKeyUp, InputTypeShort);
    const unsigned opens = storage_file_opens;
    input(&air, InputKeyUp, InputTypeRepeat);
    assert(storage_file_opens == opens);
    assert(log_append(433945000, -66, false, true));
    boar_air_open(&air, BoarAirLog);
    assert_log(&air, 433945000, -66, false);
    BoarAir restarted = {0};
    boar_air_init(&restarted);
    boar_air_open(&restarted, BoarAirMemory);
    assert(restarted.memories[0].frequency == 433945000 && restarted.memories[0].wide);
    input(&restarted, InputKeyOk, InputTypeShort);
    assert(restarted.view == BoarAirRf && tuned == 433945000);
    assert(!boar_air_back(&restarted));
    assert(restarted.view == BoarAirMemory && restarted.memory_index == 0);
    input(&restarted, InputKeyOk, InputTypeLong);
    assert(!restarted.memories[0].frequency);
    restarted.scan_source = BoarScanFavorites;
    boar_air_open(&restarted, BoarAirScan);
    assert(restarted.scan_source == BoarScanDefault && restarted.scan_count == BoarScanChannels);
    input(&restarted, InputKeyRight, InputTypeShort);
    assert(restarted.scan_source == BoarScanBand300);
    boar_air_stop(&restarted);
    char text[18];
    frequency_text(text, sizeof(text), 433945000);
    assert(!strcmp(text, "433.945 MHz"));

    for(size_t i = 0; i < 100; ++i) {
        boar_air_open(&restarted, BoarAirRf);
        input(&restarted, InputKeyOk, InputTypeShort);
        assert(boar_air_wait(&restarted) == 80);
        step(&restarted, 80, -80);
        input(&restarted, InputKeyDown, InputTypeLong);
        assert(boar_air_back(&restarted));
        assert(!radio_started && !radio_rx && !async_rx && !speaker_owned && !mirror);
        assert(boar_air_wait(&restarted) == FuriWaitForever);

        boar_air_open(&restarted, BoarAirScan);
        assert(boar_air_wait(&restarted) == 120);
        step(&restarted, 120, -95);
        assert(boar_air_back(&restarted));

        boar_air_open(&restarted, BoarAirLog);
        assert(restarted.log_valid && boar_air_back(&restarted));
        assert(!open_storage_records && !live_file_handles && !radio_started);
    }
    remove(BOAR_SETTINGS_PATH);
    BoarAir settings = {0};
    boar_air_init(&settings);
    boar_air_open(&settings, BoarAirRf);
    input(&settings, InputKeyUp, InputTypeShort);
    input(&settings, InputKeyUp, InputTypeLong);
    input(&settings, InputKeyUp, InputTypeShort);
    assert(!boar_air_back(&settings));
    input(&settings, InputKeyOk, InputTypeShort);
    input(&settings, InputKeyOk, InputTypeShort);
    assert(settings.channel.frequency == 868350000 && settings.channel.wide);
    assert(settings.rf_audio_preference == BoarAudioOff && settings.settings_dirty);
    boar_air_stop(&settings);

    boar_air_open(&settings, BoarAirScan);
    input(&settings, InputKeyLeft, InputTypeShort);
    input(&settings, InputKeyUp, InputTypeShort);
    input(&settings, InputKeyDown, InputTypeLong);
    input(&settings, InputKeyOk, InputTypeLong);
    assert(settings.scan_source == BoarScanBand779 && settings.scan_threshold == -70);
    assert(!settings.scan_sound && settings.scan_log);
    boar_air_stop(&settings);
    short_write = true;
    boar_air_save_settings(&settings);
    assert(settings.settings_dirty);
    boar_air_save_settings(&settings);
    assert(!settings.settings_dirty);

    BoarAir rebooted = {0};
    boar_air_init(&rebooted);
    boar_air_open(&rebooted, BoarAirRf);
    assert(tuned == 868350000 && rebooted.channel.wide && !speaker_owned);
    boar_air_stop(&rebooted);
    boar_air_open(&rebooted, BoarAirScan);
    assert(tuned == 779000000 && rebooted.scan_threshold == -70);
    assert(!rebooted.scan_sound && !rebooted.scan_log);
    boar_air_stop(&rebooted);
    assert(remove(BOAR_SETTINGS_PATH) == 0);
    assert(!open_storage_records && !live_file_handles);
    return 0;
}
