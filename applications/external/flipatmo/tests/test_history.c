#include "../netatmo_history.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint32_t reference(int y, int mo, int d, int h, int mi, int s) {
    struct tm tm = {
        .tm_year = y - 1900,
        .tm_mon = mo - 1,
        .tm_mday = d,
        .tm_hour = h,
        .tm_min = mi,
        .tm_sec = s};
    return (uint32_t)(timegm(&tm) - 946684800);
}

static void add_to_report(const char* line, void* context) {
    NetatmoRecord record;
    if(netatmo_record_parse(line, &record)) netatmo_report_add(context, &record);
}

/* With a file name: print its report, to compare with another program. */
static int report_file(const char* path) {
    FILE* file = fopen(path, "rb");
    if(!file) return 1;
    static NetatmoReport report;
    NetatmoLines lines = {0};
    char chunk[777];
    size_t size;
    while((size = fread(chunk, 1, sizeof(chunk), file)) > 0)
        netatmo_lines_feed(&lines, chunk, size, add_to_report, &report);
    fclose(file);
    netatmo_report_finish(&report);
    for(uint8_t i = 0; i < report.count; ++i) {
        const NetatmoReportModule* m = &report.modules[i];
        char first[20], last[20];
        netatmo_time_format(m->first, first, sizeof(first));
        netatmo_time_format(m->last, last, sizeof(last));
        printf(
            "%08lX %u %s %s %ddBm",
            (unsigned long)m->id,
            (unsigned)m->records,
            first,
            last,
            m->strongest);
        for(uint8_t k = 0; k < NetatmoMetricCount; ++k)
            printf(
                " %d/%d/%d",
                (int)m->stats[k].min,
                (int)netatmo_stats_average(&m->stats[k]),
                (int)m->stats[k].max);
        printf("\n");
    }
    return 0;
}

int main(int argc, char** argv) {
    if(argc > 1) return report_file(argv[1]);
    char text[24];

    /* Every day of the century, against the C library */
    for(int y = 2000; y < 2100; ++y) {
        for(int mo = 1; mo <= 12; ++mo) {
            int days = mo == 2                                     ? (y % 4 ? 28 : 29) :
                       (mo == 4 || mo == 6 || mo == 9 || mo == 11) ? 30 :
                                                                     31;
            for(int d = 1; d <= days; ++d) {
                uint32_t time = netatmo_time(y, mo, d, 23, 59, 58);
                assert(time == reference(y, mo, d, 23, 59, 58));
                char expected[48];
                snprintf(expected, sizeof(expected), "%04d-%02d-%02d 23:59", y, mo, d);
                netatmo_time_format(time, text, sizeof(text));
                assert(!strcmp(text, expected));
            }
        }
    }
    assert(netatmo_time(2000, 1, 1, 0, 0, 0) == 0);

    NetatmoRecord r;
    assert(netatmo_record_parse(
        "2026-12-24 00:01:41,01123403,Indoor,-0.4,60,1148,152759,,,5522,-76,-93,", &r));
    assert(r.id == 0x01123403 && r.kind == NetatmoKindIndoor && r.co2_raw == 152759);
    assert(r.time == netatmo_time(2026, 12, 24, 0, 1, 41));
    assert(
        r.metrics ==
        (1 << NetatmoMetricTemp | 1 << NetatmoMetricHumidity | 1 << NetatmoMetricCo2));
    assert(r.value[NetatmoMetricTemp] == -4 && r.value[NetatmoMetricHumidity] == 600);
    assert(r.value[NetatmoMetricCo2] == 11480);
    assert(r.rssi == -93);
    assert(netatmo_record_parse("2026-12-24 00:01:41,01123405,Wind,,,,,12.3,270,5522,,-93,", &r));
    assert(r.kind == NetatmoKindWind && r.metrics == 1 << NetatmoMetricWind);
    assert(r.value[NetatmoMetricWind] == 123 && r.co2_raw == 0);
    assert(netatmo_record_parse(
        "2026-12-24 08:15:30,01849103,Rain gauge,,,,,,,2313,-71,-97,count 290 data 17", &r));
    assert(r.kind == NetatmoKindRain && !r.metrics && r.rssi == -97);

    /* What the app writes can be read back. */
    NetatmoReading reading = {
        .id = 0x01123402,
        .kind = NetatmoKindOutdoor,
        .temp_c = -12.3f,
        .humidity = 100,
        .battery_mv = 5300,
        .fields = NetatmoFieldTemp | NetatmoFieldHumidity | NetatmoFieldBattery};
    char row[256];
    assert(netatmo_csv_row(
        &reading, "2028-02-29 12:00:00", 0, 0, NULL, -70, "869.0", row, sizeof(row)));
    assert(netatmo_record_parse(row, &r) && r.kind == NetatmoKindOutdoor && r.metrics == 5);
    assert(r.value[NetatmoMetricTemp] == -123 && r.value[NetatmoMetricHumidity] == 1000);
    assert(netatmo_record_parse("2028-02-29 12:00:00,0012347E,Base,,,,,,,,,-61,02 03", &r));
    assert(r.kind == NetatmoKindBase && !r.metrics && !r.co2_raw && r.rssi == -61);
    assert(!r.cycle_ms);
    assert(netatmo_record_parse(
        "2028-02-29 12:00:00,0012347E,Base,,,,,,,,,-61,02 03 cycle 6.409s", &r));
    assert(r.cycle_ms == 6409 && r.rssi == -61);
    /* The report shows the shortest one, as the others are multiples. */
    static NetatmoReport cycles;
    static const uint32_t seen[] = {0, 12817, 6409, 0, 19226};
    for(uint8_t i = 0; i < 5; ++i) {
        r.cycle_ms = seen[i];
        netatmo_report_add(&cycles, &r);
    }
    assert(cycles.count == 1 && cycles.modules[0].cycle_ms == 6409);
    /* also as written by the app */
    NetatmoReading base = {.id = 0x0012347E, .kind = NetatmoKindBase, .link_count = 1};
    char base_row[256];
    assert(netatmo_csv_row(
        &base, "2028-02-29 12:00:00", 0, 10060, NULL, -61, "869.0", base_row, sizeof(base_row)));
    assert(netatmo_record_parse(base_row, &r) && r.cycle_ms == 10060);

    /* What a base and its modules did not hear.  Another station does not count. */
    {
        static const char* const lines[] = {
            "2026-12-28 12:00:00,01129102,Outdoor,5.0,90,,,,,2655,-87,-67,",
            "2026-12-28 12:00:00,01139102,Outdoor,5.0,90,,,,,2655,-87,-67,",
            "2026-12-28 12:00:01,0012907E,Base,,,,,,,,,-69,02 03 cycle 6.409s missed 02:12 of 94",
            ("2026-12-28 12:10:01,0012907E,Base,,,,,,,,,-69,"
             "02 03 cycle 6.409s M>B 02:12 of 94 B>M 02:3/80 03:0/85"),
            "2026-12-28 12:20:01,0012907E,Base,,,,,,,,,-69,02 03 M>B none of 90 B>M 02:1/70 data 25",
        };
        static NetatmoReport links;
        for(uint8_t i = 0; i < sizeof(lines) / sizeof(lines[0]); ++i) {
            assert(netatmo_record_parse(lines[i], &r));
            netatmo_report_add(&links, &r);
        }
        netatmo_report_finish(&links); /* removes module 03, which was only polled */
        const NetatmoReportModule* m = links.modules;
        assert(links.count == 3 && m[0].id == 0x0012907E && m[1].id == 0x01129102);
        assert(m[1].to_base.missed == 12 && m[1].to_base.total == 184);
        assert(m[1].to_module.missed == 4 && m[1].to_module.total == 150);
        assert(m[0].to_base.missed == 12 && m[0].to_base.total == 368);
        assert(m[0].to_module.missed == 4 && m[0].to_module.total == 235);
        assert(!m[2].to_base.total && !m[2].to_module.total);
    }

    const char* bad[] = {
        "",
        NETATMO_CSV_HEADER,
        "2026-12-24 00:01:41",
        "2026-12-24 00:01:41,",
        "2026-12-24 00:01:41,0112",
        "2026-12-24 00:01:41,01123403,Module,,,,,,,,-83,-90,data 06011234037DAD0000,869.0\n",
        "2026-12-24 00:01:41,,Radio,,,,,,,,,,listening at 869.0 MHz,\n", /* not a device */
        "2026-12-24 00:01:41,01123403,Indoor",
        "2026-12-24 00:01:41,01123403,Indoor,19.0,5",
        "2026-13-24 00:01:41,01123403,Indoor,19.0,50,,,,,",
        "26-12-24 00:01:41,01123403,Indoor,1,2,,,,,",
        "2026-12-24 00:01:41,0112340G,Indoor,19.0,50,,,,,",
        "2026-12-24 00:01:41,01123403,Indoor,x,50,,,,,",
        "2026-12-24 00:01:41,01123403,Indoor,-,50,,,,,",
        "2026-12-24 00:01:41,01123403,Indoor,1.,50,,,,,",
        "2026-12-24 00:01:41,01123403,Indoor,99999999999,50,,,,,"};
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
        assert(!netatmo_record_parse(bad[i], &r));

    /* Frequencies; older files have none. */
    char freqs[48];
    netatmo_freqs_format(0x7f, freqs, sizeof(freqs));
    assert(!strcmp(freqs, "869.0 869.4 869.8 916.0 916.4 916.8 922.4"));
    netatmo_freqs_format(0, freqs, sizeof(freqs));
    assert(!freqs[0]);
    static const char radio[] = "2026-12-24 00:01:41,,Radio,,,,,,,,,,listening at ";
    char settings[120];
    uint32_t when;
    snprintf(settings, sizeof(settings), "%s869.0 869.4 869.8 MHz; bases hidden,", radio);
    assert(netatmo_record_listened(settings, &when) == 7 && !netatmo_record_parse(settings, &r));
    assert(when == netatmo_time(2026, 12, 24, 0, 1, 41));
    snprintf(settings, sizeof(settings), "%s922.4 MHz,", radio);
    assert(netatmo_record_listened(settings, &when) == 0x40);
    assert(!netatmo_record_listened(NETATMO_CSV_HEADER, &when));
    assert(
        !netatmo_record_listened("2026-12-24 00:01:41,01123403,Indoor,1.0,60,,,,,1,,1,", &when));
    static NetatmoReport heard;
    add_to_report("2026-12-24 00:01:41,01123403,Indoor,1.0,60,,,,,1,,-1,", &heard);
    assert(heard.count == 1 && !heard.modules[0].freqs && !heard.freqs);
    add_to_report("2026-12-24 00:02:41,01123403,Indoor,1.0,60,,,,,1,,-1,,869.0", &heard);
    add_to_report(
        "2026-12-24 00:03:41,01123403,Unknown,,,,,,,,,-1,sync 1234 data 00,869.8", &heard);
    add_to_report("2026-12-24 00:04:41,0012347E,Base,,,,,,,,,-1,02 03 cycle 6.409s,869.0", &heard);
    assert(heard.count == 2 && heard.modules[0].freqs == 1 && heard.modules[1].freqs == 5);
    assert(heard.freqs == 5 && heard.modules[0].cycle_ms == 6409);

    /* The current calibration wins; without one, the saved ppm stays. */
    NetatmoCo2Cal cal = {.id = 0x01123403, .raw = 150000, .ppm = 800};
    netatmo_record_parse("2026-12-24 00:01:41,01123403,Indoor,1.0,60,1148,150000,,,1,,1,", &r);
    netatmo_record_calibrate(&r, &cal, 1);
    assert(r.value[NetatmoMetricCo2] == 8000);
    netatmo_record_parse("2026-12-24 00:01:41,01123404,Indoor,1.0,60,1148,150000,,,1,,1,", &r);
    netatmo_record_calibrate(&r, &cal, 1);
    assert(r.value[NetatmoMetricCo2] == 11480);
    netatmo_record_parse("2026-12-24 00:01:41,01123403,Indoor,1.0,60,,150000,,,1,,1,", &r);
    assert(!(r.metrics & 1 << NetatmoMetricCo2));
    netatmo_record_calibrate(&r, &cal, 1);
    assert(r.metrics & 1 << NetatmoMetricCo2);

    /* Report: files in any order, pieces of any size, a long line */
    const char* csv = NETATMO_CSV_HEADER
        "2026-12-24 10:00:00,01123403,Indoor,20.0,60,,,,,1,,-93,\n"
        "2026-12-24 11:00:00,01123403,Indoor,21.0,50,,,,,1,-70,-58,\n"
        "2026-12-24 11:00:00,00112340,Other,,,,,,,,,-60,"
        "00112233445566778899AABBCCDDEEFF00112233445566778899AABBCCDDEEFF0011223344556677889900\n"
        "2026-12-23 09:00:00,01123403,Indoor,-1.0,40,900,,,,1,,1,\n"
        "2026-12-24 12:00:00,01123403,Ind";
    for(size_t step = 1; step < 130; ++step) {
        static NetatmoReport report;
        memset(&report, 0, sizeof(report));
        NetatmoLines lines = {0};
        for(size_t i = 0; i < strlen(csv); i += step) {
            size_t left = strlen(csv) - i;
            netatmo_lines_feed(&lines, csv + i, left < step ? left : step, add_to_report, &report);
        }
        assert(report.count == 2 && !report.full);
        assert(report.modules[0].strongest == -60 && report.modules[1].strongest == -58);
        assert(report.modules[0].id == 0x00112340 && report.modules[0].records == 1);
        const NetatmoReportModule* m = &report.modules[1];
        assert(m->records == 3 && m->kind == NetatmoKindIndoor);
        assert(m->first == netatmo_time(2026, 12, 23, 9, 0, 0));
        assert(m->last == netatmo_time(2026, 12, 24, 11, 0, 0));
        const NetatmoStats* t = &m->stats[NetatmoMetricTemp];
        assert(t->min == -10 && t->max == 210 && netatmo_stats_average(t) == 133);
        assert(t->max_time == netatmo_time(2026, 12, 24, 11, 0, 0) && t->min_time == m->first);
        assert(m->strongest_time == netatmo_time(2026, 12, 24, 11, 0, 0));
        NetatmoOverview all;
        netatmo_report_overview(&report, &all);
        assert(all.modules == 1 && all.unknown == 1 && !all.bases);
        assert(all.first == m->first && all.last == m->last && all.records == m->records + 1);
        assert(m->stats[NetatmoMetricCo2].count == 1 && m->stats[NetatmoMetricWind].count == 0);
        assert(netatmo_stats_average(&m->stats[NetatmoMetricWind]) == 0);
    }
    static NetatmoReport many;
    for(uint32_t i = 0; i < 100; ++i) {
        r.id = i * 7919 % 100;
        netatmo_report_add(&many, &r);
    }
    assert(many.count == NETATMO_REPORT_MAX && many.full);
    for(uint8_t i = 1; i < many.count; ++i)
        assert(many.modules[i - 1].id < many.modules[i].id);

    /* A lot of noise does not push out real modules, and is gone at the end. */
    memset(&many, 0, sizeof(many));
    for(uint32_t i = 0; i < 2000; ++i) {
        memset(&r, 0, sizeof(r));
        r.id = i * 2654435761u;
        r.kind = NetatmoKindOther;
        if(i % 100 == 99) {
            r.id = 0x01000000 + i / 100 % 10;
            r.kind = NetatmoKindOutdoor;
            r.metrics = 1 << NetatmoMetricTemp;
        } else if(i % 2) {
            r.kind = NetatmoKindIndoor; /* as seen once, without values */
        }
        netatmo_report_add(&many, &r);
        for(uint8_t k = 1; k < many.count; ++k)
            assert(many.modules[k - 1].id < many.modules[k].id);
    }
    netatmo_report_finish(&many);
    assert(many.count == 10 && !many.full);
    for(uint8_t i = 0; i < 10; ++i)
        assert(many.modules[i].id == 0x01000000u + i && many.modules[i].records == 2);

    /* A single record is enough for a base station. */
    memset(&many, 0, sizeof(many));
    memset(&r, 0, sizeof(r));
    r.id = 0x00000100;
    r.kind = NetatmoKindBase;
    netatmo_report_add(&many, &r);
    netatmo_report_finish(&many);
    assert(many.count == 1);

    /* Fahrenheit as on the other screens, and whole numbers without "-0" */
    for(int32_t tenths = -600; tenths <= 900; ++tenths) {
        char expected[16], text[16];
        snprintf(expected, sizeof(expected), "%.1f", (double)netatmo_fahrenheit(tenths * 0.1f));
        int32_t f = netatmo_tenths_fahrenheit(tenths);
        snprintf(
            text, sizeof(text), "%s%d.%d", f < 0 ? "-" : "", abs((int)f) / 10, abs((int)f) % 10);
        assert(!strcmp(text, expected));
    }
    assert(netatmo_tenths_round(-4) == 0 && netatmo_tenths_round(-5) == -1);
    assert(netatmo_tenths_round(4) == 0 && netatmo_tenths_round(125) == 13);

    /* Lowest CO2 level: one odd value does not count, also as the first or last one,
     * and other modules and readings without CO2 do not matter. */
    static const uint32_t raws[] = {190000, 146000, 0, 147000, 180000, 0, 146500, 149000, 148500};
    NetatmoFreshAir air = {.id = 7};
    memset(&r, 0, sizeof(r));
    for(uint8_t i = 0; i < sizeof(raws) / sizeof(raws[0]); ++i) {
        r.id = 7;
        r.co2_raw = raws[i];
        netatmo_fresh_air_add(&air, &r);
        assert(i > 0 || !air.raw);
        r.id = 8;
        r.co2_raw = 170000;
        netatmo_fresh_air_add(&air, &r);
    }
    assert(air.raw == 148500);
    r.id = 7;
    r.co2_raw = 199000;
    netatmo_fresh_air_add(&air, &r);
    assert(air.raw == 148500); /* the last one alone */

    /* The first time of a value, whatever the order */
    {
        static NetatmoReport report;
        memset(&r, 0, sizeof(r));
        r.id = 5;
        r.metrics = 1 << NetatmoMetricTemp;
        static const uint32_t order[] = {300, 100, 200};
        for(uint8_t i = 0; i < 3; ++i) {
            r.time = order[i];
            r.rssi = -50;
            netatmo_report_add(&report, &r);
        }
        const NetatmoStats* t = &report.modules[0].stats[NetatmoMetricTemp];
        assert(t->min_time == 100 && t->max_time == 100);
        assert(report.modules[0].strongest_time == 100);
        char pretty[24];
        netatmo_time_pretty(netatmo_time(2028, 2, 29, 8, 5, 59), false, pretty, sizeof(pretty));
        assert(!strcmp(pretty, "29 Feb 08:05"));
        netatmo_time_pretty(netatmo_time(2026, 12, 1, 23, 59, 0), true, pretty, sizeof(pretty));
        assert(!strcmp(pretty, "01 Dec 2026 23:59"));
    }

    /* A valve: target and opening from the last column, also if the line is cut behind them */
    {
        char line[] = "2026-12-28 12:00:00,01129103,Valve,20.6,,,,,,3000,-80,-90,"
                      "target 21.5 open 20 valve 24.0 demand 100 state 10 number 87 data 25";
        assert(netatmo_record_parse(line, &r) && r.kind == NetatmoKindValve && r.rssi == -90);
        assert(r.value[NetatmoMetricTemp] == 206 && r.value[NetatmoMetricTarget] == 215);
        assert(r.value[NetatmoMetricOpen] == 200 && r.metrics & 1 << NetatmoMetricOpen);
        line[strlen(
            "2026-12-28 12:00:00,01129103,Valve,20.6,,,,,,3000,-80,-90,target 21.5 open 2")] = 0;
        assert(netatmo_record_parse(line, &r) && !(r.metrics & 1 << NetatmoMetricOpen));
        assert(r.metrics & 1 << NetatmoMetricTarget);

        static NetatmoTrend valve;
        netatmo_trend_init(&valve, r.id, r.time - 1800, 3600);
        netatmo_trend_add(&valve, &r);
        assert(!netatmo_trend_target(&valve, 44, &r.value[0]));
        assert(netatmo_trend_target(&valve, 45, &r.value[0]) && r.value[0] == 215);
        assert(netatmo_trend_target(&valve, 89, &r.value[0]) && r.value[0] == 215);
        r.time -= 2000;
        r.value[NetatmoMetricTarget] = 180;
        netatmo_trend_add(&valve, &r);
        assert(netatmo_trend_target(&valve, 0, &r.value[0]) && r.value[0] == 180);
    }

    /* A thermostat; up to v2.0 without the temperature of the room */
    assert(netatmo_record_parse(
        "2026-12-28 12:00:00,01129104,Thermostat,,,,,,,4154,-80,-90,target 21.0 number 81 data 2E",
        &r));
    assert(r.metrics == 1 << NetatmoMetricTarget && r.value[NetatmoMetricTarget] == 210);
    assert(r.demand == NETATMO_DEMAND_UNKNOWN);
    assert(netatmo_record_parse(
        "2026-12-28 12:00:00,01129104,Thermostat,20.4,,,,,,4154,-80,-90,"
        "target 21.0 demand 100 number 0 data 2E",
        &r));
    assert(r.value[NetatmoMetricTemp] == 204 && r.value[NetatmoMetricTarget] == 210);
    assert(r.demand == 100);

    /* A single record without values: noise, but not from a thermostat */
    {
        static NetatmoReport single;
        assert(netatmo_record_parse(
            "2026-12-28 12:00:00,01129104,Thermostat,,,,,,,4154,-80,-90,number 81 data 2E", &r));
        netatmo_report_add(&single, &r);
        r.id++;
        r.kind = NetatmoKindOther;
        netatmo_report_add(&single, &r);
        netatmo_report_finish(&single);
        assert(single.count == 1 && single.modules[0].kind == NetatmoKindThermostat);
    }

    /* Each base before its modules, the busiest station first, other devices last */
    {
        static NetatmoReport sorted;
        static const struct {
            uint32_t id;
            uint8_t records;
        } seen[] = {
            {0x0012907E, 5}, /* the most of a single base, but not with its modules */
            {0x0034907E, 2},
            {0x01129102, 1},
            {0x01349103, 3},
            {0x01349102, 2},
            {0x01230045, 90},
            {0x01569104, 8}, /* its base was not heard */
        };
        static const uint32_t order[] = {
            0x01569104, 0x0034907E, 0x01349102, 0x01349103, 0x0012907E, 0x01129102, 0x01230045};
        memset(&r, 0, sizeof(r));
        r.metrics = 1 << NetatmoMetricTemp;
        for(uint8_t i = 0; i < 7; ++i) {
            r.id = seen[i].id;
            for(uint8_t k = 0; k < seen[i].records; ++k)
                netatmo_report_add(&sorted, &r);
        }
        netatmo_report_finish(&sorted);
        assert(sorted.count == 7);
        for(uint8_t i = 0; i < 7; ++i)
            assert(sorted.modules[i].id == order[i]);
        assert(sorted.modules[0].records == 8 && sorted.modules[6].records == 90);
    }

    /* Trend */
    static NetatmoTrend trend;
    netatmo_trend_init(&trend, 7, 1000, 3600);
    memset(&r, 0, sizeof(r));
    r.id = 7;
    r.metrics = 1 << NetatmoMetricTemp;
    int32_t value;
    const uint32_t times[] = {999, 1000, 1001, 4599, 4600};
    for(uint8_t i = 0; i < 5; ++i) {
        r.time = times[i];
        r.value[NetatmoMetricTemp] = -10 * (i + 1);
        netatmo_trend_add(&trend, &r);
    }
    r.id = 8;
    r.time = 2000;
    netatmo_trend_add(&trend, &r);
    const NetatmoTrendMetric* t = &trend.metrics[NetatmoMetricTemp];
    assert(t->stats.count == 3 && t->stats.min == -40 && t->stats.max == -20 && t->last == -40);
    assert(netatmo_trend_column(t, 0, &value) && value == -25);
    assert(netatmo_trend_column(t, NETATMO_TREND_COLUMNS - 1, &value) && value == -40);
    assert(!netatmo_trend_column(t, 1, &value));
    assert(netatmo_trend_max_gap(&trend) == 23);
    trend.span = 24 * 3600;
    assert(netatmo_trend_max_gap(&trend) == 1);

    /* The left edge of a graph that starts later; columns are 40 s wide. */
    bool gap;
    netatmo_trend_init(&trend, 7, 10000, 3600);
    r.id = 7;
    r.time = 10400;
    r.value[NetatmoMetricTemp] = 200;
    netatmo_trend_add(&trend, &r);
    assert(netatmo_trend_needs_earlier(&trend));
    assert(!netatmo_trend_edge(&trend, t, &value, &gap));
    r.time = 6399; /* too old */
    netatmo_trend_add(&trend, &r);
    assert(netatmo_trend_needs_earlier(&trend));
    r.time = 6400;
    r.value[NetatmoMetricTemp] = 100;
    netatmo_trend_add(&trend, &r);
    assert(!netatmo_trend_needs_earlier(&trend));
    assert(netatmo_trend_edge(&trend, t, &value, &gap) && value == 190 && gap);
    r.time = 9600;
    netatmo_trend_add(&trend, &r);
    r.time = 9000; /* not the latest */
    r.value[NetatmoMetricTemp] = 0;
    netatmo_trend_add(&trend, &r);
    assert(netatmo_trend_edge(&trend, t, &value, &gap) && value == 150 && !gap);
    assert(t->stats.count == 1 && t->stats.min == 200 && t->last == 200);
    r.time = 10000; /* now it starts at the edge by itself */
    netatmo_trend_add(&trend, &r);
    assert(!netatmo_trend_edge(&trend, t, &value, &gap));

    /* What the modules of a base missed, both directions together.  Few answers are joined
     * with the next ones. */
    {
        static const char* const lines[] = {
            "2026-12-28 12:00:00,0012907E,Base,,,,,,,,,-69,03 02 M>B 02:1 of 1 B>M 02:1/1",
            "2026-12-28 12:10:00,0012907E,Base,,,,,,,,,-69,03 02 M>B 02:4 of 49 B>M 02:0/9",
            "2026-12-28 12:20:00,0012907E,Base,,,,,,,,,-69,03 02 M>B 02:20 of 50 B>M 02:5/50",
            "2026-12-28 12:30:00,0012907E,Base,,,,,,,,,-69,03 02 04 M>B 03:9 of 10 B>M 04:1/2",
            "2026-12-28 11:50:00,0012907E,Base,,,,,,,,,-69,03 02 05 M>B none of 50 B>M 02:0/1",
            "2026-12-28 11:29:00,0012907E,Base,,,,,,,,,-69,03 02 M>B 02:50 of 50",
        };
        static NetatmoTrend missed;
        netatmo_record_time(lines[0], &r.time);
        netatmo_trend_init(&missed, 0x0012907E, r.time, 3600);
        for(uint8_t i = 0; i < 6; ++i) {
            if(i == 4) {
                assert(missed.link_count == 3);
                netatmo_trend_join(&missed);
                assert(missed.link_count == 2 && netatmo_trend_needs_earlier(&missed));
            }
            assert(netatmo_record_parse(lines[i], &r));
            netatmo_trend_add(&missed, &r);
        }
        assert(!netatmo_trend_needs_earlier(&missed));
        const NetatmoTrendLink* link = &missed.links[0];
        assert(link[0].number == 2 && link[1].number == 3 && missed.link_count == 2);
        assert(!link->total[0] && link->missed[15] == 6 && link->total[15] == 60);
        /* The rest at the end counts for the last column. */
        assert(link->missed[30] == 25 && link->total[30] == 110 && !link->total[45]);
        assert(netatmo_trend_link_max(link) == 227);
        assert(link->all.missed == 31 && link->all.total == 170);
        assert(netatmo_trend_link_edge(&missed, link, &value, &gap) && value == 50 && gap);
        /* A column with many answers keeps the share. */
        netatmo_trend_init(&missed, 0x0012907E, r.time, 3600);
        for(uint8_t i = 0; i < 9; ++i)
            netatmo_trend_add(&missed, &r);
        assert(link->all.total == 450 && link->missed[0] == link->total[0] && link->total[0] > 99);
    }

    /* Clock of a heating module: the latest one counts, a cut frame has none. */
    {
        static const char frame[] =
            "39011291027DB9FF000E10008200128200150014000000001651000D080000006B200809051F090011223344"
            "5566778822080250023B101B0000CE46";
        static const char* const times[] = {"09:08:30", "09:08:35", "09:08:20"};
        NetatmoReport* report = calloc(1, sizeof(NetatmoReport));
        char line[256];
        for(uint8_t i = 0; i < 3; ++i) {
            snprintf(
                line,
                sizeof(line),
                "2026-11-20 %s,01129102,Thermostat,,,,,,,4155,-71,-90,target 13.0 number 81 data %s",
                times[i],
                frame);
            assert(netatmo_record_parse(line, &r) && r.clock);
            netatmo_report_add(report, &r);
        }
        assert(report->count == 1 && report->modules[0].clock_offset == -3);
        line[strlen(line) - 1] = 0;
        assert(netatmo_record_parse(line, &r) && !r.clock);
        free(report);
    }

    /* An undocumented frame does not change the kind of a known module, in any order.  Rows of
     * the base count for a module also before its own first one, but do not add a module. */
    for(uint8_t backwards = 0; backwards < 2; ++backwards) {
        static const char* const lines[] = {
            "2026-12-28 10:00:00,0012907E,Base,,,,,,,,,-70,"
            "03 04 cycle 6.409s M>B 03:5 of 50 B>M 03:1/40 04:0/40",
            "2026-12-28 10:01:00,01129103,Indoor,20.0,50,,400000,,,5500,-70,-60,",
            "2026-12-28 10:10:00,0012907E,Base,,,,,,,,,-70,"
            "03 04 cycle 6.409s M>B 03:5 of 50 B>M 03:1/40 04:0/40",
            "2026-12-28 10:11:00,01129103,Unknown,,,,,,,,,-60,0C01129103",
        };
        NetatmoReport* report = calloc(1, sizeof(NetatmoReport));
        for(uint8_t i = 0; i < 4; ++i) {
            assert(netatmo_record_parse(lines[backwards ? 3 - i : i], &r));
            netatmo_report_add(report, &r);
        }
        netatmo_report_finish(report);
        const NetatmoReportModule* m = &report->modules[1];
        assert(report->count == 2 && report->modules[0].kind == NetatmoKindBase);
        assert(m->id == 0x01129103 && m->kind == NetatmoKindIndoor && m->records == 2);
        assert(m->last - m->first == 600 && m->first % 3600 == 60);
        assert(m->to_base.missed == 10 && m->to_base.total == 100);
        assert(m->to_module.missed == 2 && m->to_module.total == 80);
        assert(report->modules[0].to_base.total == 200);
        free(report);
    }

    /* Heat demand of the valves of a base; a valve counts for 15 minutes. */
    {
        static const char* const lines[] = {
            "2026-12-28 11:55:00,01129102,Valve,20.0,,,,,,,,-69,target 21.0 demand 40 state 10 ",
            "2026-12-28 12:00:00,01129103,Valve,20.0,,,,,,,,-69,target 21.0 demand 100 state 10 ",
            "2026-12-28 12:00:01,01139103,Valve,20.0,,,,,,,,-69,target 21.0 demand 90 state 10 ",
            "2026-12-28 12:05:00,01129102,Valve,20.0,,,,,,,,-69,target 21.0 demand 0 state 10 ",
            "2026-12-28 12:05:20,01129103,Valve,20.0,,,,,,,,-69,target 21.0 demand 0 state 10 ",
        };
        static NetatmoTrend heat;
        uint8_t average = 0, last = 0;
        netatmo_record_time(lines[1], &r.time);
        netatmo_trend_init(&heat, 0x0012907E, r.time, 3600);
        assert(!netatmo_trend_heat(&heat, &average, &last));
        for(uint8_t i = 0; i < 5; ++i) {
            assert(netatmo_record_parse(lines[i], &r) && r.demand <= 100);
            netatmo_trend_add(&heat, &r);
        }
        netatmo_trend_join(&heat);
        const uint8_t* columns = heat.heat.columns;
        assert(columns[0] == 70 && columns[6] == 70); /* 40 s each */
        assert(columns[7] == 60); /* 20 s of 70 and 20 s of 50 */
        assert(columns[8] == 0 && columns[29] == 0);
        assert(columns[31] == NETATMO_DEMAND_UNKNOWN && columns[89] == NETATMO_DEMAND_UNKNOWN);
        assert(netatmo_trend_heat(&heat, &average, &last) && last == 0 && average > 15);
        netatmo_trend_init(&heat, 7, 1000, 3600);
        assert(!netatmo_trend_heat(&heat, &average, &last));
    }

    printf("All history tests passed.\n");
    return 0;
}
