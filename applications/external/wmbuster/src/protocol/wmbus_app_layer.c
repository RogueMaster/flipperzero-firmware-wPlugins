#include "wmbus_app_layer.h"
#include <stdio.h>
#include <string.h>

/* DIF data length lookup (EN 13757-3 §6.4). */
static int dif_data_len(uint8_t dif_field) {
    switch(dif_field & 0x0F) {
    case 0x0:
        return 0; /* no data */
    case 0x1:
        return 1;
    case 0x2:
        return 2;
    case 0x3:
        return 3;
    case 0x4:
        return 4;
    case 0x5:
        return 4; /* 32-bit real */
    case 0x6:
        return 6;
    case 0x7:
        return 8;
    case 0x8:
        return 0; /* selection for readout */
    case 0x9:
        return 1; /* 2-digit BCD */
    case 0xA:
        return 2; /* 4-digit BCD */
    case 0xB:
        return 3; /* 6-digit BCD */
    case 0xC:
        return 4; /* 8-digit BCD */
    case 0xD:
        return -1; /* variable length, follows */
    case 0xE:
        return 6; /* 12-digit BCD */
    case 0xF:
        return 0; /* manufacturer-specific marker */
    }
    return 0;
}

static bool dif_is_bcd(uint8_t dif_field) {
    uint8_t f = dif_field & 0x0F;
    return f == 0x9 || f == 0xA || f == 0xB || f == 0xC || f == 0xE;
}

static int64_t read_int_le(const uint8_t* p, int n) {
    /* Unsigned accumulator: shifting a signed 8-byte value overflows. */
    uint64_t v = 0;
    for(int i = n - 1; i >= 0; i--)
        v = (v << 8) | p[i];
    if(n < 8 && (p[n - 1] & 0x80)) {
        for(int i = n; i < 8; i++)
            v |= ((uint64_t)0xFF << (i * 8));
    }
    return (int64_t)v;
}

/* The most negative binary integer of 2 bytes or more is no number but "no
 * value" (EN 13757-3 Annex A type B; wmbusmeters dvparser.cc
 * isCompactSignedBinaryIllegalValue, which applies it to compact profiles).
 * Not all ones, a real -1, and not one byte: 0x80 may be an unsigned 128. */
static bool int_is_no_value(const uint8_t* p, int n) {
    if(n < 2 || p[n - 1] != 0x80) return false;
    for(int i = 0; i < n - 1; i++)
        if(p[i]) return false;
    return true;
}

/* Packed BCD, little-endian. Returns false when a nibble is not a digit
 * (A-E, or F anywhere but the leading sign nibble): the meter reports
 * "no value" that way, wmbusmeters #2192. */
static bool read_bcd(const uint8_t* p, int n, bool signed_msb, int64_t* out) {
    /* EN 13757-3 §6.4.3: sign lives in the top nibble of the MSB. */
    /* More than 18 digits do not fit an int64_t (LVAR allows up to 15
     * bytes): no value, instead of a signed overflow. */
    if(n < 1 || n > 9) return false;
    int64_t v = 0;
    bool neg = signed_msb && (p[n - 1] & 0xF0) == 0xF0;
    for(int i = n - 1; i >= 0; i--) {
        uint8_t hi = (p[i] >> 4) & 0x0F;
        uint8_t lo = p[i] & 0x0F;
        if(i == n - 1 && neg) hi = 0;
        if(hi > 9 || lo > 9) return false;
        v = v * 100 + hi * 10 + lo;
    }
    *out = neg ? -v : v;
    return true;
}

/* A version or model whose field holds a number, not text: valid BCD, or an
 * integer with unprintable bytes other than zero padding at the ends. After
 * wmbusmeters extractReadableString. */
static bool text_is_number(uint8_t dif, const uint8_t* d, int n) {
    int64_t v;
    if(dif_is_bcd(dif)) return read_bcd(d, n, false, &v);
    if((dif & 0x0F) == 0x5 || (dif & 0x0F) == 0xD) return false;
    while(n > 0 && d[n - 1] == 0)
        n--;
    int i = 0;
    while(i < n && d[i] == 0)
        i++;
    if(i == n) return true; /* all zero */
    for(; i < n; i++)
        if(d[i] < 0x20 || d[i] >= 0x7F) return true;
    return false;
}

/* VIF lookup tables — three of them, mirroring EN 13757-3 Annex C and
 * cross-checked against wmbusmeters' canonical table at
 * `wmbusmeters/src/dvparser.h:30-78`:
 *
 *   k_vif      — primary VIFs (no extension prefix)
 *   k_vif_fb   — extension after primary == 0xFB / 0x7B
 *   k_vif_fd   — extension after primary == 0xFD / 0x7D
 *
 * Each entry covers a contiguous run of VIF codes; the sub-bits within
 * the run encode the decimal exponent offset relative to exp_base. The
 * `kind_hint` lets the parser route bytes through string/integer/raw
 * decoders without re-checking the VIF code (e.g. ModelVersion is
 * rendered as ASCII when an integer data field holds text). */

typedef enum {
    VifKindAuto = 0, /* honour DIF data field (BCD/int/real/etc.)   */
    VifKindAscii, /* ASCII reversed, or hex: text_is_number() */
    VifKindHex, /* render bytes as hex (error flags, raw IDs)  */
    VifKindDate, /* date (2 bytes, type G) or date + time (4, F) */
} VifKindHint;

typedef struct {
    uint8_t mask; /* mask applied to VIF (without ext bit 0x80) */
    uint8_t match; /* expected value after mask */
    int8_t exp_base; /* 10^x = exp_base + (vif & ~mask) */
    uint8_t kind; /* VifKindHint; here it fills the padding: 12 bytes, not 16 */
    const char* quantity;
    const char* unit;
} VifEntry;

/* Primary VIFs (no extension marker). EN 13757-3 §6.4.4 + Annex C. */
static const VifEntry k_vif[] = {
    /* Energy: 0000_0xxx → 10^(x-3) Wh */
    {0x78, 0x00, -3, VifKindAuto, "Energy", "Wh"},
    /* Energy: 0000_1xxx → 10^(x-3) kJ */
    {0x78, 0x08, -3, VifKindAuto, "Energy", "kJ"},
    /* Volume: 0001_0xxx → 10^(x-6) m^3 */
    {0x78, 0x10, -6, VifKindAuto, "Volume", "m^3"},
    /* Mass:   0001_1xxx → 10^(x-3) kg */
    {0x78, 0x18, -3, VifKindAuto, "Mass", "kg"},
    /* Power:  0010_1xxx → 10^(x-3) W */
    {0x78, 0x28, -3, VifKindAuto, "Power", "W"},
    /* Power:  0011_0xxx → 10^(x-3) kJ/h */
    {0x78, 0x30, -3, VifKindAuto, "Power", "kJ/h"},
    /* Volume flow */
    {0x78, 0x38, -6, VifKindAuto, "VolFlow", "m^3/h"},
    {0x78, 0x40, -7, VifKindAuto, "VolFlow", "m^3/min"},
    {0x78, 0x48, -9, VifKindAuto, "VolFlow", "m^3/s"},
    {0x78, 0x50, -3, VifKindAuto, "MassFlow", "kg/h"},
    /* Temperatures (4-wide runs each) */
    {0x7C, 0x58, -3, VifKindAuto, "FlowTemp", "C"},
    {0x7C, 0x5C, -3, VifKindAuto, "RetTemp", "C"},
    {0x7C, 0x60, -3, VifKindAuto, "TempDiff", "K"},
    {0x7C, 0x64, -3, VifKindAuto, "ExtTemp", "C"},
    /* Pressure 1 mbar .. 1000 bar */
    {0x7C, 0x68, -3, VifKindAuto, "Pressure", "bar"},
    /* Lifetime / averaging counters (units encoded in sub-bits, but
     * the user-visible value is "raw integer ticks" for our purposes). */
    /* Time: the low two bits pick the unit (s, min, h, d), not an
     * exponent. Actuality duration 0x74.. is what gateways append. */
    {0x7F, 0x20, 0, VifKindAuto, "OnTime", "s"},
    {0x7F, 0x21, 0, VifKindAuto, "OnTime", "min"},
    {0x7F, 0x22, 0, VifKindAuto, "OnTime", "h"},
    {0x7F, 0x23, 0, VifKindAuto, "OnTime", "d"},
    {0x7F, 0x24, 0, VifKindAuto, "Operating", "s"},
    {0x7F, 0x25, 0, VifKindAuto, "Operating", "min"},
    {0x7F, 0x26, 0, VifKindAuto, "Operating", "h"},
    {0x7F, 0x27, 0, VifKindAuto, "Operating", "d"},
    {0x7F, 0x70, 0, VifKindAuto, "Averaging", "s"},
    {0x7F, 0x71, 0, VifKindAuto, "Averaging", "min"},
    {0x7F, 0x72, 0, VifKindAuto, "Averaging", "h"},
    {0x7F, 0x73, 0, VifKindAuto, "Averaging", "d"},
    {0x7F, 0x74, 0, VifKindAuto, "Actuality", "s"},
    {0x7F, 0x75, 0, VifKindAuto, "Actuality", "min"},
    {0x7F, 0x76, 0, VifKindAuto, "Actuality", "h"},
    {0x7F, 0x77, 0, VifKindAuto, "Actuality", "d"},
    /* Date type G (16-bit) and DateTime type F (32-bit) */
    {0xFF, 0x6C, 0, VifKindAuto, "Date", ""},
    {0xFF, 0x6D, 0, VifKindAuto, "DateTime", ""},
    /* Heat-cost allocator (dimensionless), fabrication & enhanced IDs,
     * bus address. */
    {0xFF, 0x6E, 0, VifKindAuto, "HCA", "u"},
    {0xFF, 0x78, 0, VifKindAuto, "FabNo", ""},
    {0xFF, 0x79, 0, VifKindAuto, "EnhancedID", ""},
    {0xFF, 0x7A, 0, VifKindAuto, "BusAddr", ""},
};

/* Extension VIF table after primary 0xFB. EN 13757-3:2018 Table 14, as
 * implemented by github.com/tudborg/exmbus vif_table_fb.ex; the US and
 * Fahrenheit codes it lists as withdrawn in 2004 follow the older table
 * at m-bus.com/documentation-wired/08-appendix, section 8.4.4 b. Codes
 * in neither stay Unknown: a guessed unit is worse than no row. */
static const VifEntry k_vif_fb[] = {
    {0x7E, 0x00, -1, VifKindAuto, "Energy", "MWh"},
    {0x7E, 0x02, 0, VifKindAuto, "Q-energy", "kvarh"},
    {0x7E, 0x04, 0, VifKindAuto, "S-energy", "kVAh"},
    {0x7E, 0x08, -1, VifKindAuto, "Energy", "GJ"},
    {0x7E, 0x10, 2, VifKindAuto, "Volume", "m^3"},
    {0x7C, 0x14, -3, VifKindAuto, "Q-power", "kvar"},
    {0x7E, 0x18, 2, VifKindAuto, "Mass", "t"},
    {0x7E, 0x1A, -1, VifKindAuto, "Humidity", "%RH"},
    {0x7F, 0x20, 0, VifKindAuto, "Volume", "ft^3"},
    {0x7F, 0x21, -1, VifKindAuto, "Volume", "ft^3"},
    {0x7E, 0x22, -1, VifKindAuto, "Volume", "USgal"},
    {0x7F, 0x24, -3, VifKindAuto, "VolFlow", "gal/m"},
    {0x7F, 0x25, 0, VifKindAuto, "VolFlow", "gal/m"},
    {0x7F, 0x26, 0, VifKindAuto, "VolFlow", "gal/h"},
    {0x7E, 0x28, -1, VifKindAuto, "Power", "MW"},
    /* Phase angle, voltage to voltage and voltage to current: the vif.rs of
     * github.com/hupe1980/mbus-kit, pyMBusMaster and scambus agree; no public
     * telegram has one. */
    {0x7F, 0x2A, -1, VifKindAuto, "AngleUU", "deg"},
    {0x7F, 0x2B, -1, VifKindAuto, "AngleUI", "deg"},
    /* wmbusmeters drivers/src/gransystems.xmq 02FB2D, em24.xmq 02FB2E. */
    {0x7C, 0x2C, -3, VifKindAuto, "Frequency", "Hz"},
    {0x7E, 0x30, -1, VifKindAuto, "Power", "GJ/h"},
    {0x7C, 0x34, -3, VifKindAuto, "S-power", "kVA"},
    {0x7C, 0x58, -3, VifKindAuto, "FlowTemp", "F"},
    {0x7C, 0x5C, -3, VifKindAuto, "RetTemp", "F"},
    {0x7C, 0x60, -3, VifKindAuto, "TempDiff", "F"},
    {0x7C, 0x64, -3, VifKindAuto, "ExtTemp", "F"},
};

/* Extension VIF table after primary 0xFD. EN 13757-3 Table 14b/c.
 * This is the "parameter & administrative" extension — most of the
 * non-numeric metadata (model name, firmware, error flags, …) lives
 * here. */
static const VifEntry k_vif_fd[] = {
    /* Credit / debit (8-digit BCD) */
    {0x7C, 0x00, -3, VifKindAuto, "Credit", "EUR"},
    {0x7C, 0x04, -3, VifKindAuto, "Debit", "EUR"},
    /* Identification / metadata (single-byte VIF) */
    {0x7F, 0x08, 0, VifKindAuto, "AccessNo", ""},
    {0x7F, 0x09, 0, VifKindAuto, "Medium", ""},
    {0x7F, 0x0A, 0, VifKindAuto, "Manuf", ""},
    {0x7F, 0x0B, 0, VifKindHex, "ParamSet", ""},
    {0x7F, 0x0C, 0, VifKindAscii, "Model", ""},
    {0x7F, 0x0D, 0, VifKindAscii, "HWVer", ""},
    {0x7F, 0x0E, 0, VifKindAscii, "FWVer", ""},
    {0x7F, 0x0F, 0, VifKindAscii, "SWVer", ""},
    {0x7F, 0x10, 0, VifKindAuto, "Location", ""},
    {0x7F, 0x11, 0, VifKindAuto, "Customer", ""},
    {0x7F, 0x12, 0, VifKindAuto, "AccessLvl", ""},
    {0x7F, 0x13, 0, VifKindAuto, "PassWord", ""},
    {0x7F, 0x16, 0, VifKindAuto, "Password", ""},
    {0x7F, 0x17, 0, VifKindHex, "ErrFlags", ""},
    {0x7F, 0x18, 0, VifKindHex, "ErrMask", ""},
    {0x7F, 0x1A, 0, VifKindHex, "DigitalOut", ""},
    {0x7F, 0x1B, 0, VifKindHex, "DigitalIn", ""},
    {0x7F, 0x1C, 0, VifKindAuto, "BaudRate", "Bd"},
    /* Duration since last readout: the low two bits pick the unit. */
    {0x7F, 0x2C, 0, VifKindAuto, "SinceRead", "s"},
    {0x7F, 0x2D, 0, VifKindAuto, "SinceRead", "min"},
    {0x7F, 0x2E, 0, VifKindAuto, "SinceRead", "h"},
    {0x7F, 0x2F, 0, VifKindAuto, "SinceRead", "d"},
    /* Tariff: start (date type by length: m-bus.com, 08-appendix, note 2
     * to section 8.4.4 a) and duration (min, h, d). */
    {0x7F, 0x30, 0, VifKindDate, "TariffStart", ""},
    {0x7F, 0x31, 0, VifKindAuto, "TariffDur", "min"},
    {0x7F, 0x32, 0, VifKindAuto, "TariffDur", "h"},
    {0x7F, 0x33, 0, VifKindAuto, "TariffDur", "d"},
    /* Dimensionless / counter */
    {0x7F, 0x3A, 0, VifKindAuto, "Counter", ""},
    /* Voltage  0100_xxxx → 10^(x-9)  V  (16 codes) */
    {0x70, 0x40, -9, VifKindAuto, "Voltage", "V"},
    /* Amperage 0101_xxxx → 10^(x-12) A  (16 codes) */
    {0x70, 0x50, -12, VifKindAuto, "Current", "A"},
    /* Reset / cumulation counters */
    {0x7F, 0x60, 0, VifKindAuto, "Resets", ""},
    {0x7F, 0x61, 0, VifKindAuto, "Cumul", ""},
    /* Special supplier info (manufacturer-specific blob) */
    {0x7F, 0x67, 0, VifKindHex, "Supplier", ""},
    /* FD 68-6F are durations, the low two bits pick the unit (h, d,
     * months, years): m-bus.com/documentation-wired/08-appendix section
     * 8.4.4 a, and libmbus mbus_vib_unit_lookup_fd. Reactive and
     * apparent energy are FB codes, not these. */
    {0x7F, 0x68, 0, VifKindAuto, "SinceCumul", "h"},
    {0x7F, 0x69, 0, VifKindAuto, "SinceCumul", "d"},
    {0x7F, 0x6A, 0, VifKindAuto, "SinceCumul", "mo"},
    {0x7F, 0x6B, 0, VifKindAuto, "SinceCumul", "y"},
    {0x7F, 0x6C, 0, VifKindAuto, "BattTime", "h"},
    {0x7F, 0x6D, 0, VifKindAuto, "BattTime", "d"},
    {0x7F, 0x6E, 0, VifKindAuto, "BattTime", "mo"},
    {0x7F, 0x6F, 0, VifKindAuto, "BattTime", "y"},
    /* RF level (EN 13757-3 FD 71, signed dBm); gateways append it. FD 70
     * and up is not phase or frequency: those are FB codes. */
    {0x7F, 0x71, 0, VifKindAuto, "RfLevel", "dBm"},
    /* Remaining battery (days) */
    {0x7F, 0x74, 0, VifKindAuto, "BatteryDays", "d"},
};

static const VifEntry* vif_table_lookup(const VifEntry* tbl, size_t n, uint8_t vif) {
    uint8_t v = vif & 0x7F;
    for(size_t i = 0; i < n; i++) {
        if((v & tbl[i].mask) == tbl[i].match) return &tbl[i];
    }
    return NULL;
}

static const VifEntry* vif_lookup(uint8_t vif) {
    return vif_table_lookup(k_vif, sizeof(k_vif) / sizeof(k_vif[0]), vif);
}
static const VifEntry* vif_lookup_fb(uint8_t vife) {
    return vif_table_lookup(k_vif_fb, sizeof(k_vif_fb) / sizeof(k_vif_fb[0]), vife);
}
static const VifEntry* vif_lookup_fd(uint8_t vife) {
    return vif_table_lookup(k_vif_fd, sizeof(k_vif_fd) / sizeof(k_vif_fd[0]), vife);
}

/* DIF/VIF walker. */

static void hdr_push(WmbusRecord* r, uint8_t b) {
    if(r->hdr_len < sizeof(r->hdr)) r->hdr[r->hdr_len++] = b;
}

/* Consume the combinable VIFEs that follow `prev` and note what they do to
 * the record. Codes: EN 13757-3 combinable VIFE and record error tables
 * (m-bus.com/documentation-wired/08-appendix 8.4.5 and 6.6;
 * github.com/tudborg/exmbus vife.ex follows the 2018 edition). `date_vif`:
 * the VIF is a date, so a "date of ..." qualifier keeps its meaning. */
static void read_vifes(
    const uint8_t* a,
    size_t len,
    size_t* i,
    uint8_t prev,
    bool date_vif,
    WmbusRecord* r) {
    bool table_fc = false, mfct = false;
    while((prev & 0x80) && *i < len) {
        prev = a[(*i)++];
        hdr_push(r, prev);
        uint8_t e = prev & 0x7F;
        if(mfct) continue; /* manufacturer VIFEs: no standard meaning */
        if(table_fc) {
            table_fc = false;
            if(e >= 0x01 && e <= 0x03)
                r->flags |= (uint8_t)(e << WMBUS_REC_PHASE_SHIFT);
            else
                r->flags |= WMBUS_REC_QUALIFIED;
        } else if((e >= 0x01 && e <= 0x11) || (e >= 0x15 && e <= 0x1C)) {
            r->flags |= WMBUS_REC_ERROR;
        } else if(e == 0x00 || e == 0x1D || e == 0x3B || e == 0x3E) {
            /* no error, standard data, forward flow, at base conditions */
        } else if(e == 0x3C) {
            r->flags |= WMBUS_REC_BACKWARD;
        } else if(
            e == 0x13 || e == 0x1E || e == 0x1F || (e >= 0x20 && e <= 0x39) ||
            (e >= 0x78 && e <= 0x7B)) {
            /* compact profile, per-unit or pulse weight, start date,
             * additive constant: the data is not a value in the VIF unit */
            r->flags |= WMBUS_REC_NOT_VALUE;
        } else if(
            e == 0x41 || e == 0x42 || e == 0x43 || e == 0x46 || e == 0x47 || e == 0x49 ||
            e == 0x4A || e == 0x4B || e == 0x4E || e == 0x4F || (e >= 0x50 && e <= 0x67) ||
            e == 0x6A || e == 0x6B || e == 0x6E || e == 0x6F) {
            /* a count, date or duration about the quantity */
            r->flags |= date_vif ? WMBUS_REC_QUALIFIED : WMBUS_REC_NOT_VALUE;
        } else if(e >= 0x70 && e <= 0x77) {
            r->exponent = (int8_t)(r->exponent + (e & 0x07) - 6);
        } else if(e == 0x7D) {
            r->exponent = (int8_t)(r->exponent + 3);
        } else if(e == 0x7C) {
            table_fc = true;
        } else {
            r->flags |= WMBUS_REC_QUALIFIED;
            mfct = (e == 0x7F);
        }
    }
}

size_t wmbus_app_parse(const uint8_t* a, size_t len, WmbusRecordCb cb, void* ctx) {
    size_t i = 0;
    size_t produced = 0;
    while(i < len) {
        WmbusRecord r;
        memset(&r, 0, sizeof(r));

        /* Skip idle fillers */
        if(a[i] == 0x2F) {
            i++;
            continue;
        }
        if(a[i] == 0x0F || a[i] == 0x1F) {
            /* Manufacturer-specific data follows until end. */
            r.kind = WmbusValueRaw;
            r.quantity = "Manufacturer";
            r.unit = "";
            r.raw = &a[i + 1];
            r.raw_len = (uint8_t)((len - i - 1) > 255 ? 255 : (len - i - 1));
            r.hdr[0] = a[i];
            r.hdr_len = 1;
            if(cb) cb(&r, ctx);
            produced++;
            break;
        }

        /* DIF + DIFE chain */
        uint8_t dif = a[i++];
        r.hdr[r.hdr_len++] = dif;
        r.storage_no = (dif >> 6) & 0x01; /* LSB of storage */
        r.func = (dif >> 4) & 0x03;
        unsigned k = 0;
        while(i < len && (a[i - 1] & 0x80)) {
            uint8_t dife = a[i++];
            if(r.hdr_len < sizeof(r.hdr)) r.hdr[r.hdr_len++] = dife;
            /* A number too large for its field saturates, so it can never
             * wrap round to 0 and pass for the current value. The shift
             * counts stay below the width of int. */
            uint8_t st = dife & 0x0F, ta = (dife >> 4) & 0x03, su = (dife >> 6) & 0x01;
            if(k < 3)
                r.storage_no |= (uint16_t)(st << (1 + 4 * k));
            else if(st)
                r.storage_no = UINT16_MAX;
            if(k < 4)
                r.tariff |= (uint8_t)(ta << (2 * k));
            else if(ta)
                r.tariff = UINT8_MAX;
            if(k < 8)
                r.subunit |= (uint8_t)(su << k);
            else if(su)
                r.subunit = UINT8_MAX;
            k++;
        }

        /* VIF + VIFE chain.
         *
         * EN 13757-3 / OMS encodes the VIF in up to two bytes:
         *   - primary VIF in [vif & 0x7F]
         *   - if primary == 0xFB or 0xFD: the *next* VIFE byte holds
         *     the actual VIF code in an extension table
         *   - if primary == 0x7C / 0xFC: the next byte is a length
         *     and that many ASCII bytes follow before any further VIFE
         *
         * Additional VIFE bytes after the "real" VIF carry semantic
         * modifiers (error states, backward flow, correction factors,
         * ...): read_vifes().
         *
         * The two extension markers are matched by their LOW bits
         * (0x7B = 0xFB & 0x7F, 0x7D = 0xFD & 0x7F) so the high bit
         * (continuation) is irrelevant. */
        if(i >= len) break;
        uint8_t vif = a[i++];
        uint8_t vif_low = vif & 0x7F;
        VifKindHint kind_hint = VifKindAuto;
        if(r.hdr_len < sizeof(r.hdr)) r.hdr[r.hdr_len++] = vif;

        const VifEntry* ve = NULL;
        bool plain_text_vif = false;
        char plain_text_buf[16];
        size_t plain_text_len = 0;

        if(vif_low == 0x7B || vif_low == 0x7D) {
            /* Extension VIF — must be followed by another VIFE byte. */
            if(i >= len) break;
            uint8_t vife = a[i++];
            if(r.hdr_len < sizeof(r.hdr)) r.hdr[r.hdr_len++] = vife;
            ve = (vif_low == 0x7B) ? vif_lookup_fb(vife) : vif_lookup_fd(vife);
            if(ve) {
                r.quantity = ve->quantity;
                r.unit = ve->unit;
                r.exponent = (int8_t)(ve->exp_base + (vife & ~ve->mask & 0x7F));
                kind_hint = ve->kind;
            }
            read_vifes(a, len, &i, vife, kind_hint == VifKindDate, &r);
        } else if(vif_low == 0x7C) {
            /* Plain-text VIF: next byte is the length (LVAR), followed
             * by ASCII characters in reverse byte order, optionally
             * followed by VIFE flag bytes. The text is the *quantity*
             * label; the actual data field comes after. */
            if(i >= len) break;
            uint8_t tlen = a[i++];
            if(r.hdr_len < sizeof(r.hdr)) r.hdr[r.hdr_len++] = tlen;
            if((size_t)tlen > len - i) break;
            /* Skip the whole text, keep only what fits the label. */
            uint8_t keep = tlen;
            if(keep > sizeof(plain_text_buf) - 1) keep = sizeof(plain_text_buf) - 1;
            for(uint8_t k = 0; k < keep; k++) {
                char ch = (char)a[i + tlen - 1 - k];
                plain_text_buf[k] = ch == ' ' ? '_' : ch; /* one-word label */
                if(r.hdr_len < sizeof(r.hdr)) r.hdr[r.hdr_len++] = a[i + k];
            }
            plain_text_buf[keep] = 0;
            plain_text_len = keep;
            i += tlen;
            plain_text_vif = true;
            r.quantity = plain_text_buf;
            r.unit = "";
            read_vifes(a, len, &i, vif, false, &r);
        } else {
            /* Standard primary VIF + optional VIFE chain. */
            ve = vif_lookup(vif);
            if(ve) {
                r.quantity = ve->quantity;
                r.unit = ve->unit;
                r.exponent = (int8_t)(ve->exp_base + (vif & ~ve->mask & 0x7F));
                kind_hint = ve->kind;
            }
            read_vifes(a, len, &i, vif, vif_low == 0x6C || vif_low == 0x6D, &r);
        }
        if(!ve && !plain_text_vif) {
            r.quantity = "Unknown";
            r.unit = "";
        }
        (void)plain_text_len;

        /* Length & data */
        int dlen = dif_data_len(dif);
        /* LVAR (EN 13757-3 Table 5): 0 text, 1 positive BCD,
         * 2 negative BCD, 3 binary; -1 = not a variable-length field. */
        int lvar = -1;
        if(dlen < 0) {
            if(i >= len) break;
            uint8_t lv = a[i++];
            if(lv <= 0xBF) {
                lvar = 0;
                dlen = lv;
            } else if(lv <= 0xCF) {
                lvar = 1;
                dlen = lv - 0xC0;
            } else if(lv <= 0xDF) {
                lvar = 2;
                dlen = lv - 0xD0;
            } else if(lv <= 0xEF) {
                lvar = 3;
                dlen = lv - 0xE0;
            } else
                break; /* F0-FF reserved: the rest cannot be framed */
            if(dlen == 0) {
                /* Empty variable field: nothing to show, keep walking. */
                r.kind = WmbusValueNone;
                r.raw = &a[i];
                r.raw_len = 0;
                if(cb) cb(&r, ctx);
                produced++;
                continue;
            }
        }
        if(dlen == 0 || (size_t)dlen > len - i) {
            r.kind = WmbusValueNone;
            r.raw = &a[i];
            r.raw_len = 0;
            if(cb) cb(&r, ctx);
            produced++;
            /* "No data" and "selection for readout" have no bytes to skip. */
            if((dif & 0x07) == 0) continue;
            break;
        }

        const uint8_t* d = &a[i];
        i += dlen;
        r.raw = d;
        r.raw_len = (uint8_t)dlen;

        /* VIF-driven overrides for non-numeric metadata. The hint
         * forces the data to be rendered as ASCII (firmware/model
         * strings) or hex (error flags / supplier blobs) regardless
         * of the DIF's numeric data field. A version that is a
         * number is hex too: that keeps the leading zeros of BCD. */
        if(kind_hint == VifKindAscii && text_is_number(dif, d, dlen)) kind_hint = VifKindHex;
        if(lvar == 1 || lvar == 2) {
            int64_t v;
            if(read_bcd(d, dlen, false, &v)) {
                r.kind = WmbusValueBcd;
                r.i = (lvar == 2) ? -v : v;
            } else {
                r.kind = WmbusValueNone;
            }
        } else if(lvar == 3) {
            /* Binary: shown as hex, most significant byte first. */
            r.kind = WmbusValueString;
            int wp = 0;
            int max_n = (int)sizeof(r.s) - 1;
            for(int k = dlen - 1; k >= 0 && wp + 2 <= max_n; k--)
                wp += snprintf(r.s + wp, sizeof(r.s) - (size_t)wp, "%02X", d[k]);
            r.s[wp] = 0;
            r.s_len = (size_t)wp;
        } else if(lvar == 0) {
            r.kind = WmbusValueString;
            int max_n = (int)sizeof(r.s) - 1;
            uint8_t n = (uint8_t)((dlen > max_n) ? max_n : dlen);
            /* LSB-first text: the last byte is the first character. */
            for(int k = 0; k < n; k++) {
                uint8_t ch = d[dlen - 1 - k];
                r.s[k] = (ch >= 0x20 && ch < 0x7F) ? (char)ch : '.';
            }
            r.s[n] = 0;
            r.s_len = n;
        } else if(kind_hint == VifKindAscii && dlen > 0) {
            r.kind = WmbusValueString;
            int max_n = (int)sizeof(r.s) - 1;
            int n = (dlen > max_n) ? max_n : dlen;
            int wp = 0;
            for(int k = n - 1; k >= 0; k--) {
                uint8_t ch = d[k];
                r.s[wp++] = (ch >= 0x20 && ch < 0x7F) ? (char)ch : '.';
            }
            r.s[wp] = 0;
            r.s_len = (size_t)wp;
        } else if(kind_hint == VifKindHex && dlen > 0) {
            r.kind = WmbusValueString;
            int wp = 0;
            int max_n = (int)sizeof(r.s) - 1;
            for(int k = dlen - 1; k >= 0 && wp + 2 <= max_n; k--) {
                wp += snprintf(r.s + wp, sizeof(r.s) - (size_t)wp, "%02X", d[k]);
            }
            r.s[wp] = 0;
            r.s_len = (size_t)wp;
        } else if(kind_hint == VifKindDate && (dif & 0x0F) != 2 && (dif & 0x0F) != 4) {
            r.kind = WmbusValueNone; /* no date type of that length */
        } else if(dif_is_bcd(dif)) {
            int64_t v;
            if(read_bcd(d, dlen, true, &v)) {
                r.kind = WmbusValueBcd;
                r.i = v;
            } else {
                r.kind = WmbusValueNone; /* A-E nibbles: no value */
            }
        } else if((vif & 0x7F) == 0x6C || (kind_hint == VifKindDate && dlen == 2)) {
            /* 16-bit "type G" date */
            if(dlen >= 2) {
                uint16_t w = (uint16_t)(d[0] | (d[1] << 8));
                int day = w & 0x1F;
                int mon = (w >> 8) & 0x0F;
                int yr = ((w >> 5) & 0x07) | (((w >> 12) & 0x0F) << 3);
                /* FFFF (month 15) is "not set": left empty, so the
                 * record is skipped, as wmbusmeters prints "". Year 127
                 * means "every year". */
                if(day && mon && mon <= 12 && yr <= 99)
                    snprintf(r.s, sizeof(r.s), "%04d-%02d-%02d", 2000 + yr, mon, day);
                r.kind = WmbusValueDate;
                r.s_len = strlen(r.s);
            }
        } else if((vif & 0x7F) == 0x6D || kind_hint == VifKindDate) {
            /* EN 13757-3 Annex A. The DIF length picks the type:
             *   3 bytes "type J": sec, min, hour (exmbus data_type.ex)
             *   4 bytes "type F": min, hour, day|yr_lo, mon|yr_hi
             *   6 bytes "type I": sec, min, hour|wday, day|yr_lo,
             *                     mon|yr_hi, week
             * Year = bits 5-7 of the day byte (low 3) and bits 4-7 of
             * the month byte (high 4). F also has the century, bits 5-6 of
             * the hour byte: 1900 + 100 x n, where 0 with a year up to 80
             * is an old meter's 20xx (exmbus data_type.ex decode_type_f,
             * libmbus mbus_data_tm_decode). Bit 7 of the minute byte in F and
             * I says the time is invalid (libmbus mbus_data_tm_decode).
             * The summer-time flags (F: bit 7 of the hour byte) and the
             * other spare bits are masked off: the fields already hold
             * local time, so there is nothing to add. */
            if(dlen == 3) {
                int sec = d[0] & 0x3F, min = d[1] & 0x3F, hr = d[2] & 0x1F;
                if(sec <= 59 && min <= 59 && hr <= 23)
                    snprintf(r.s, sizeof(r.s), "%02d:%02d:%02d", hr, min, sec);
                r.quantity = "Time";
                r.kind = WmbusValueDate;
                r.s_len = strlen(r.s);
            } else if(dlen == 4 || dlen == 6) {
                const uint8_t* t = (dlen == 6) ? d + 1 : d;
                int sec = (dlen == 6) ? (d[0] & 0x3F) : -1;
                int min = t[0] & 0x3F;
                int hr = t[1] & 0x1F;
                int day = t[2] & 0x1F;
                int mon = t[3] & 0x0F;
                int yr = ((t[2] >> 5) & 0x07) | (((t[3] >> 4) & 0x0F) << 3);
                int century = (dlen == 4) ? (t[1] >> 5) & 0x03 : 1;
                if(century == 0 && yr <= 80) century = 1;
                if(!(t[0] & 0x80) && sec <= 59 && min <= 59 && hr <= 23 && day && mon &&
                   mon <= 12 && yr <= 99)
                    snprintf(
                        r.s,
                        sizeof(r.s),
                        "%04d-%02d-%02d %02d:%02d",
                        1900 + 100 * century + yr,
                        mon,
                        day,
                        hr,
                        min);
                /* Seconds only if they fit the detail canvas's
                 * 19-character value column. */
                size_t n = strlen(r.s);
                if(n && sec >= 0 && n + 3 <= 19) snprintf(r.s + n, sizeof(r.s) - n, ":%02d", sec);
                r.kind = WmbusValueDate;
                r.s_len = strlen(r.s);
            } /* other lengths: skipped, as before */
        } else if((dif & 0x0F) == 0x5) {
            /* 32-bit IEEE 754 float */
            union {
                uint32_t u;
                float f;
            } u = {0};
            u.u = (uint32_t)(d[0] | (d[1] << 8) | (d[2] << 16) | ((uint32_t)d[3] << 24));
            r.kind = WmbusValueReal;
            r.r = u.f;
            /* Like integers, the VIF exponent scales the value. */
            for(int e = r.exponent; e > 0; e--)
                r.r *= 10.0f;
            for(int e = r.exponent; e < 0; e++)
                r.r /= 10.0f;
        } else if((dif & 0x0F) == 0xD) {
            /* Variable-length string */
            r.kind = WmbusValueString;
            int max_n = (int)sizeof(r.s) - 1;
            uint8_t n = (uint8_t)((dlen > max_n) ? max_n : dlen);
            for(int k = 0; k < n; k++)
                r.s[k] = d[n - 1 - k]; /* LSB-first reversed */
            r.s[n] = 0;
            r.s_len = n;
        } else if(!int_is_no_value(d, dlen)) {
            r.kind = WmbusValueInt;
            r.i = read_int_le(d, dlen);
        }

        /* Flagged by the meter, or not a value at all: hand on no value. */
        if(r.flags & (WMBUS_REC_ERROR | WMBUS_REC_NOT_VALUE)) r.kind = WmbusValueNone;

        if(cb) cb(&r, ctx);
        produced++;
    }
    return produced;
}

/* Renderer: short labels + real units, no scientific notation, drops
 * uninformative records. Lines are "Label  Value" (two spaces, no
 * colon) so the detail canvas splits them like driver output (Unknown, zero fillers, empty dates). */
typedef struct {
    char* out;
    size_t cap;
    size_t pos;
    uint8_t emitted;
    uint8_t max_rows;
    uint8_t pass; /* RenderPass */
    /* Sets of quantities, see total_bit(). */
    uint8_t total; /* a current total that is not 0, or an error */
    uint8_t zero; /* a current total of 0, its row not written yet */
    uint8_t zero_rows; /* so many of them may still be written */
} RenderCtx;

/* Rows come out in passes over the records, each in telegram order: the
 * meter list shows the first row, so current readings lead, and stored ones
 * must not crowd the others out of the row limit. */
typedef enum {
    RenderReadings, /* current numbers and errors */
    RenderPartial, /* current too, but per tariff, sub-unit, phase or VIFE */
    RenderDates, /* and the backward-flow registers */
    RenderInfo, /* texts and the meter's housekeeping */
    RenderHistory, /* stored, maximum, minimum */
    RenderPassCount,
} RenderPass;

/* The detail canvas's label column. */
#define LABEL_LEN 11

static void format_scaled_int(int64_t i, int e, const char* unit, char* o, size_t cap) {
    /* Apply 10^e scale via integer math; never use float. */
    int64_t scaled = i;
    int frac_digits = 0;
    if(e >= 0) {
        while(e > 0 && scaled < (int64_t)1000000000000LL && scaled > -(int64_t)1000000000000LL) {
            scaled *= 10;
            e--;
        }
    } else {
        frac_digits = -e;
        /* Six decimals are shown: drop the finer digits from the number
         * itself, so that the rest keeps its scale. */
        while(frac_digits > 6) {
            scaled /= 10;
            frac_digits--;
        }
    }
    if(frac_digits == 0) {
        snprintf(o, cap, "%lld %s", (long long)scaled, unit ? unit : "");
        return;
    }
    int64_t divisor = 1;
    for(int k = 0; k < frac_digits; k++)
        divisor *= 10;
    int64_t whole = scaled / divisor;
    int64_t frac = scaled % divisor;
    if(frac < 0) frac = -frac;
    /* Trim trailing zeros, but never below 1 fraction digit. */
    while(frac_digits > 1 && (frac % 10) == 0) {
        frac /= 10;
        frac_digits--;
    }
    if(frac == 0)
        snprintf(o, cap, "%lld %s", (long long)whole, unit ? unit : "");
    else {
        char zeros[8] = "000000";
        int leading = frac_digits;
        for(int64_t tmp = frac; tmp > 0; tmp /= 10)
            leading--;
        zeros[leading < 0 ? 0 : leading] = 0;
        /* whole is 0 for -0.234: the sign would be lost. */
        snprintf(
            o,
            cap,
            "%s%lld.%s%lld %s",
            (scaled < 0 && whole == 0) ? "-" : "",
            (long long)whole,
            zeros,
            (long long)frac,
            unit ? unit : "");
    }
}

static bool record_is_zero(const WmbusRecord* r) {
    return (r->kind == WmbusValueInt || r->kind == WmbusValueBcd) && r->i == 0;
}

static bool record_is_useful(const WmbusRecord* r) {
    if(!r->quantity) return false;
    if(strcmp(r->quantity, "Unknown") == 0) return false;
    if(strcmp(r->quantity, "Manufacturer") == 0) return false;
    /* Skip integer/BCD records that are exactly zero — usually filler (a
     * current total of 0 is not: see wmbus_app_render).
     * Exception: certain *parameter* records (model/firmware/error/
     * counters) are emitted as strings, which keeps them visible
     * regardless of value. Voltage / Current zero readings are kept
     * too because they are meaningful on smart-meter disconnect, and an
     * angle of 0 is that of a plain resistive load. */
    if(record_is_zero(r)) {
        if(strcmp(r->quantity, "Voltage") == 0) return true;
        if(strcmp(r->quantity, "Current") == 0) return true;
        if(strcmp(r->quantity, "Power") == 0) return true;
        if(strcmp(r->quantity, "Frequency") == 0) return true;
        if(strcmp(r->quantity, "RfLevel") == 0) return true;
        if(strncmp(r->quantity, "Angle", 5) == 0) return true;
        return false;
    }
    /* Skip empty date strings. */
    if(r->kind == WmbusValueDate && (!r->s_len || r->s[0] == 0)) return false;
    /* Skip strings with nothing to read in them: empty, or all bytes
     * unprintable ('.') or blank. */
    if(r->kind == WmbusValueString && strspn(r->s, ". ") == strlen(r->s)) return false;
    return true;
}

/* A value of now, of the meter's own register: not stored, per tariff, per
 * sub-unit, a maximum, or narrowed by a VIFE. */
static bool record_is_current(const WmbusRecord* r) {
    return !r->storage_no && !r->tariff && !r->subunit && !r->func &&
           !(r->flags & (WMBUS_REC_BACKWARD | WMBUS_REC_QUALIFIED | WMBUS_REC_PHASE_MASK));
}

/* Label: quantity, then in this order Max / Min / Err (DIF function), Rev
 * (backward flow), L1..L3 (phase), * (a VIFE we don't name), #storage,
 * Ttariff, Usubunit. One word: the meter list cuts at the first space.
 * False when the marks do not fit: a row without them would lie. */
static bool record_label(const WmbusRecord* r, char* out, size_t cap) {
    static const char* const func[] = {"", "Max", "Min", "Err"};
    static const char* const phase[] = {"", "L1", "L2", "L3"};
    static const char* const shorter[][2] = {
        {"FlowTemp", "FlowT"},
        {"RetTemp", "RetT"},
        {"ExtTemp", "ExtT"},
        {"TempDiff", "dT"},
        {"VolFlow", "Flow"},
        {"MassFlow", "MFlow"},
        {"Pressure", "Press"},
        {"Energy", "En"},
        {"Volume", "Vol"},
        {"DateTime", "Time"},
        {"Frequency", "Freq"},
        {"Humidity", "Hum"},
        {"Operating", "OpTime"},
        {"EnhancedID", "EnhID"},
        {"TariffDur", "TDur"},
        {"TariffStart", "TStart"},
        {"AngleUU", "AngUU"},
        {"AngleUI", "AngUI"}};
    char mark[32];
    int n = snprintf(
        mark,
        sizeof(mark),
        "%s%s%s%s",
        func[r->func & 3],
        (r->flags & WMBUS_REC_BACKWARD) ? "Rev" : "",
        phase[(r->flags & WMBUS_REC_PHASE_MASK) >> WMBUS_REC_PHASE_SHIFT],
        (r->flags & WMBUS_REC_QUALIFIED) ? "*" : "");
    if(r->storage_no) n += snprintf(mark + n, sizeof(mark) - n, "#%u", (unsigned)r->storage_no);
    if(r->tariff) n += snprintf(mark + n, sizeof(mark) - n, "T%u", (unsigned)r->tariff);
    if(r->subunit) n += snprintf(mark + n, sizeof(mark) - n, "U%u", (unsigned)r->subunit);

    const char* name = r->quantity;
    if(n && strlen(name) + (size_t)n > LABEL_LEN) {
        for(size_t i = 0; i < sizeof(shorter) / sizeof(shorter[0]); i++)
            if(strcmp(name, shorter[i][0]) == 0) name = shorter[i][1];
        if(strlen(name) + (size_t)n > LABEL_LEN) return false;
    }
    snprintf(out, cap, "%s%s", name, mark);
    return true;
}

/* The bit of a record that is the meter's current total, else 0. */
static uint8_t total_bit(const WmbusRecord* r) {
    static const char* const k_total[] = {"Energy", "Volume", "Mass", "HCA"};
    if(!r->quantity || !record_is_current(r)) return 0;
    for(size_t i = 0; i < sizeof(k_total) / sizeof(k_total[0]); i++)
        if(strcmp(r->quantity, k_total[i]) == 0) return (uint8_t)(1u << i);
    return 0;
}

static void note_total(const WmbusRecord* r, void* c) {
    RenderCtx* x = (RenderCtx*)c;
    if(record_is_zero(r))
        x->zero |= total_bit(r);
    else if(r->kind != WmbusValueNone || (r->flags & WMBUS_REC_ERROR))
        x->total |= total_bit(r);
}

static RenderPass record_pass(const WmbusRecord* r) {
    if(r->storage_no || r->func) return RenderHistory;
    /* A register of its own (e.g. cooling energy), but not the reading. */
    if(r->flags & WMBUS_REC_BACKWARD) return RenderDates;
    if(!record_is_current(r)) return RenderPartial;
    if(r->kind == WmbusValueDate) return RenderDates;
    if(r->kind == WmbusValueString) return RenderInfo;
    static const char* const housekeeping[] = {
        "OnTime",
        "Operating",
        "Actuality",
        "AccessNo",
        "FabNo",
        "EnhancedID",
        "BusAddr",
        "BatteryDays",
        "RfLevel"};
    for(size_t i = 0; i < sizeof(housekeeping) / sizeof(housekeeping[0]); i++)
        if(strcmp(r->quantity, housekeeping[i]) == 0) return RenderInfo;
    return RenderReadings;
}

static void render_cb(const WmbusRecord* r, void* c) {
    RenderCtx* x = (RenderCtx*)c;
    if(x->pos >= x->cap || x->emitted >= x->max_rows) return;
    if(record_pass(r) != x->pass) return;

    uint8_t zero = record_is_zero(r) && x->zero_rows ? (total_bit(r) & x->zero) : 0;
    char val[56]; /* sign + 2 x int64 + "." + unit */
    if(r->flags & WMBUS_REC_ERROR) {
        /* Say so for a current value, or a stored one would stand first
         * and read as the reading. Errors in stored records are dropped. */
        if(!record_is_current(r) || strcmp(r->quantity, "Unknown") == 0) return;
        snprintf(val, sizeof(val), "error");
    } else {
        if(!zero && !record_is_useful(r)) return;
        switch(r->kind) {
        case WmbusValueInt:
        case WmbusValueBcd:
            format_scaled_int(r->i, r->exponent, r->unit, val, sizeof(val));
            break;
        case WmbusValueReal: {
            /* Without %f and double: their support code would take 1 KB. */
            float a = r->r < 0 ? -r->r : r->r;
            if(!(a < 1.0e15f)) return; /* NaN, infinity, no plausible value */
            if(a >= 2.0e9f) {
                /* No fraction left: the 24-bit mantissa, shifted. A cast to
                 * 64 bits would pull in the double support code. */
                union {
                    float f;
                    uint32_t u;
                } b = {a};
                long long v = (long long)((b.u & 0x7FFFFFu) | 0x800000u) << ((b.u >> 23) - 150);
                snprintf(
                    val, sizeof(val), "%s%lld %s", r->r < 0 ? "-" : "", v, r->unit ? r->unit : "");
                break;
            }
            unsigned long whole = (unsigned long)a;
            unsigned long frac = (unsigned long)((a - (float)whole) * 1000.0f + 0.5f);
            if(frac >= 1000) {
                whole++;
                frac -= 1000;
            }
            snprintf(
                val,
                sizeof(val),
                "%s%lu.%03lu %s",
                r->r < 0 ? "-" : "",
                whole,
                frac,
                r->unit ? r->unit : "");
            break;
        }
        case WmbusValueString:
        case WmbusValueDate:
            snprintf(val, sizeof(val), "%s", r->s);
            break;
        case WmbusValueRaw: {
            size_t k = r->raw_len < 6 ? r->raw_len : 6;
            char* p = val;
            *p = 0;
            for(size_t i = 0; i < k; i++)
                p += snprintf(p, val + sizeof(val) - p, "%02X", r->raw[i]);
            if(r->raw_len > k) snprintf(p, val + sizeof(val) - p, "..");
            break;
        }
        default:
            return; /* WmbusValueNone — skip silently */
        }
    }

    char label[48]; /* quantity and every mark */
    if(!record_label(r, label, sizeof(label))) return;
    int n = snprintf(x->out + x->pos, x->cap - x->pos, "%s  %s\n", label, val);
    if(n < 0 || (size_t)n >= x->cap - x->pos) {
        /* No row rather than a number cut in the middle. */
        x->out[x->pos] = 0;
        x->emitted = x->max_rows;
        return;
    }
    x->pos += (size_t)n;
    x->emitted++;
    if(zero) {
        x->zero &= (uint8_t)~zero;
        x->zero_rows--;
    }
}

static void render_passes(const uint8_t* a, size_t len, RenderCtx* c) {
    for(c->pass = 0; c->pass < RenderPassCount; c->pass++)
        wmbus_app_parse(a, len, render_cb, c);
}

size_t wmbus_app_render_rows(
    const uint8_t* a,
    size_t len,
    char* out,
    size_t out_size,
    uint8_t max_rows) {
    RenderCtx c = {.out = out, .cap = out_size, .max_rows = max_rows};
    if(out_size) out[0] = 0;
    render_passes(a, len, &c);

    /* record_is_useful() hides zeros as fillers. But a current total of 0 is
     * the reading (a new meter, the start of a heating season), and without
     * it a stored value would stand first. It is written if no other current
     * value of its quantity is there, into a free row, so that it pushes
     * nothing out. Only when the meter has no other current total does one
     * zero get its row in any case: the last row, the oldest stored value as
     * a rule, is then left out. */
    wmbus_app_parse(a, len, note_total, &c);
    c.zero &= (uint8_t)~c.total;
    c.zero_rows = c.max_rows - c.emitted;
    if(!c.zero_rows && !c.total) c.zero_rows = 1;
    if(c.zero && c.zero_rows) {
        c.pos = c.emitted = 0;
        render_passes(a, len, &c);
    }
    return c.pos;
}

size_t wmbus_app_render(const uint8_t* a, size_t len, char* out, size_t out_size) {
    return wmbus_app_render_rows(a, len, out, out_size, WMBUS_APP_ROWS);
}

typedef struct {
    uint32_t litres;
    bool found;
} LitresCtx;

static void litres_cb(const WmbusRecord* r, void* c) {
    LitresCtx* x = c;
    /* As in the renderer, a total of 0 counts only if no other one follows. */
    if(x->litres || !record_is_current(r) || !r->unit || strcmp(r->unit, "m^3") != 0) return;
    if(r->kind == WmbusValueInt || r->kind == WmbusValueBcd) {
        int64_t v = r->i;
        int e = r->exponent + 3;
        for(; e > 0 && v <= UINT32_MAX; e--)
            v *= 10;
        for(; e < 0; e++)
            v /= 10;
        if(r->i < 0 || v > UINT32_MAX) return;
        x->litres = (uint32_t)v;
    } else if(r->kind == WmbusValueReal) {
        float v = r->r * 1000.0f + 0.5f;
        if(!(v >= 0.0f && v < 4.0e9f)) return;
        x->litres = (uint32_t)v;
    } else {
        return;
    }
    x->found = true;
}

bool wmbus_app_litres(const uint8_t* a, size_t len, uint32_t* litres) {
    LitresCtx x = {0};
    wmbus_app_parse(a, len, litres_cb, &x);
    *litres = x.litres;
    return x.found;
}
