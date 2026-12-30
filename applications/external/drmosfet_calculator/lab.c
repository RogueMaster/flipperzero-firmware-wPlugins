#include "lab.h"
#include <stddef.h>
#include <string.h>
#define PI          ((double)3.14159265358979323846L)
#define MAX         ((double)1e99L)
#define LIGHT_SPEED ((double)299792458.0L)
const LabFormula lab_formulas[LAB_COUNT] = {
    {"Ohm: U = R*I", {"Resistance [ohm]", "Current [mA]", 0}, "V", 2},
    {"Ohm: I = U/R", {"Voltage [V]", "Resistance [ohm]", 0}, "mA", 2},
    {"Ohm: R = U/I", {"Voltage [V]", "Current [mA]", 0}, "ohm", 2},
    {"Power P = U*I", {"Voltage [V]", "Current [mA]", 0}, "W", 2},
    {"Voltage divider", {"Vin [V]", "R1 [ohm]", "R2 [ohm]"}, "V", 3},
    {"LED resistor", {"Supply [V]", "LED Vf [V]", "LED I [mA]"}, "ohm", 3},
    {"LED resistor power", {"Supply [V]", "LED Vf [V]", "LED I [mA]"}, "W", 3},
    {"RC time constant", {"Resistance [ohm]", "Cap [uF]", 0}, "ms", 2},
    {"RC cutoff freq", {"Resistance [ohm]", "Cap [uF]", 0}, "Hz", 2},
    {"R parallel", {"R1 [ohm]", "R2 [ohm]", 0}, "ohm", 2},
    {"R series", {"R1 [ohm]", "R2 [ohm]", 0}, "ohm", 2},
    {"Power P = U^2/R", {"Voltage [V]", "Resistance [ohm]", 0}, "W", 2},
    {"Power P = I^2*R", {"Current [mA]", "Resistance [ohm]", 0}, "W", 2},
    {"Divider: find R1", {"Vin [V]", "Vout [V]", "R2 [ohm]"}, "ohm", 3},
    {"Divider: find R2", {"Vin [V]", "Vout [V]", "R1 [ohm]"}, "ohm", 3},
    {"C parallel", {"C1 [uF]", "C2 [uF]", 0}, "uF", 2},
    {"C series", {"C1 [uF]", "C2 [uF]", 0}, "uF", 2},
    {"Xc capacitor", {"Freq [Hz]", "Cap [uF]", 0}, "ohm", 2},
    {"Xl inductor", {"Freq [Hz]", "Coil [mH]", 0}, "ohm", 2},
    {"LC resonance", {"Coil [mH]", "Cap [uF]", 0}, "Hz", 2},
    {"PWM duty", {"High [ms]", "Period [ms]", 0}, "%", 2},
    {"PWM average", {"High [V]", "Duty [%]", 0}, "V", 2},
    {"Frequency 1/T", {"Period [ms]", 0, 0}, "Hz", 1},
    {"Cap energy", {"Cap [uF]", "Voltage [V]", 0}, "mJ", 2},
    {"Battery ideal time", {"Capacity [mAh]", "Current [mA]", 0}, "h", 2},
    {"Gain voltage dB", {"Vout [V]", "Vin [V]", 0}, "dB", 2},
    {"Gain power dB", {"Pout [W]", "Pin [W]", 0}, "dB", 2},
    {"RLC critical R", {"Coil [mH]", "Cap [uF]", 0}, "ohm", 2},
    {"Doppler sound", {"Tone [Hz]", "Speed [m/s]", "Temp [C]"}, "Hz", 3},
    {"Doppler radio", {"Carrier [Hz]", "Speed [m/s]", 0}, "Hz", 2},
    {"EM wavelength", {"Freq [Hz]", 0, 0}, "m", 1},
    {"Antenna lambda/4", {"Freq [Hz]", 0, 0}, "m", 1},
    {"Antenna lambda/2", {"Freq [Hz]", 0, 0}, "m", 1},
    {"Speed of sound", {"Temp [C]", 0, 0}, "m/s", 1},
    {"Aquarium: water dT", {"Power [W]", "Water [L]", "Time [s]"}, "Delta T [C]", 3},
    {"Kettle: heat time", {"Power [W]", "Water [L]", "Rise [C]"}, "min", 3},
    {"Water: heat power", {"Water [L]", "Rise [C]", "Time [s]"}, "W", 3},
    {"Room: air dT", {"Power [W]", "Air [m3]", "Time [s]"}, "Delta T [C]", 3},
    {"Room: air heat time", {"Power [W]", "Air [m3]", "Rise [C]"}, "min", 3},
    {"Building: heat loss", {"Loss H [W/K]", "Rise [C]", 0}, "W", 2},
    {"Heating energy", {"Power [W]", "Time [s]", 0}, "Wh", 2},
    {"Quick: 80 W/m2", {"Area [m2]", 0, 0}, "W", 1},
    {"Area heat estimate", {"Area [m2]", "Rate [W/m2]", 0}, "W", 2},
    {"Wall: U*A*dT", {"U [W/m2K]", "Area [m2]", "Rise [C]"}, "W", 3},
    {"Building: net dT", {"Net P [W]", "Cap [Wh/K]", "Time [s]"}, "Delta T [C]", 3},
    {"Lorentz factor", {"Speed [c]", 0, 0}, "dimensionless", 1},
    {"Observer time", {"Proper time [s]", "Speed [c]", 0}, "s", 2},
    {"Proper time", {"Observer time [s]", "Speed [c]", 0}, "s", 2},
    {"Length contraction", {"Rest length [m]", "Speed [c]", 0}, "m", 2},
    {"Relativistic kinetic", {"Rest mass [kg]", "Speed [c]", 0}, "J", 2},
};
// Positive radial speed means approach; negative means recession.
bool lab_signed_input(unsigned id, unsigned field) {
    return (id == 28 && (field == 1 || field == 2)) || (id == 29 && field == 1) ||
           (id == 33 && field == 0);
}
static double sound_speed(double t) {
    // Linear approximation for dry air, used only within -50..60 C.
    return ((double)331.3L) + ((double)0.606L) * t;
}
CalcStatus lab_calculate(unsigned id, const double v[3], double* result) {
    if(id >= LAB_COUNT || !v || !result) return CalcSyntax;
    for(unsigned i = 0; i < lab_formulas[id].n; i++) {
        if(!(v[i] >= (lab_signed_input(id, i) ? -MAX : 0) && v[i] <= MAX)) return CalcDomain;
    }
    double a = v[0], b = v[1], c = v[2], r = 0;
    switch(id) {
    case 0:
        r = a * b / 1000;
        break;
    case 1:
        if(b == 0) return CalcDivZero;
        r = 1000 * a / b;
        break;
    case 2:
        if(b == 0) return CalcDivZero;
        r = 1000 * a / b;
        break;
    case 3:
        r = a * b / 1000;
        break;
    case 4:
        if(b + c == 0) return CalcDivZero;
        r = a * (c / (b + c));
        break;
    case 5:
        if(a <= b || c <= 0) return CalcDomain;
        r = 1000 * (a - b) / c;
        break;
    case 6:
        if(a <= b || c <= 0) return CalcDomain;
        r = (a - b) * c / 1000;
        break;
    case 7:
        r = a * b / 1000;
        break;
    case 8:
        if(a == 0 || b == 0) return CalcDivZero;
        r = 1000000 / (2 * PI * a * b);
        break;
    case 9:
        r = (a == 0 || b == 0) ? 0 : (a / (a + b)) * b;
        break;
    case 10:
        r = a + b;
        break;
    case 11:
        if(!b) return CalcDivZero;
        r = a * a / b;
        break;
    case 12:
        r = (a / 1000) * (a / 1000) * b;
        break;
    case 13:
        if(b == 0 || b >= a || c == 0) return CalcDomain;
        r = c * (a - b) / b;
        break;
    case 14:
        if(b == 0 || b >= a || c == 0) return CalcDomain;
        r = c * b / (a - b);
        break;
    case 15:
        r = a + b;
        break;
    case 16:
        r = (a == 0 || b == 0) ? 0 : (a / (a + b)) * b;
        break;
    case 17:
        if(a == 0 || b == 0) return CalcDivZero;
        r = 1000000 / (2 * PI * a * b);
        break;
    case 18:
        r = 2 * PI * a * b / 1000;
        break;
    case 19: {
        if(a == 0 || b == 0) return CalcDivZero;
        double q[3] = {a * b / 1000000000, 0, 0};
        ScienceResult sr = {0};
        CalcStatus s = calc_science(SciSqrt, q, &sr);
        if(s != CalcOk) return s;
        if(sr.value[0] == 0) return CalcRange;
        r = 1 / (2 * PI * sr.value[0]);
        break;
    }
    case 20:
        if(b == 0 || a > b) return CalcDomain;
        r = 100 * (a / b);
        break;
    case 21:
        if(b > 100) return CalcDomain;
        r = a * (b / 100);
        break;
    case 22:
        if(a == 0) return CalcDivZero;
        r = 1000 / a;
        break;
    case 23:
        r = a * b * b / 2000;
        break;
    case 24:
        if(b == 0) return CalcDivZero;
        r = a / b;
        break;
    case 25:
    case 26: {
        if(!a || !b) return CalcDomain;
        double q[3] = {a / b, 0, 0};
        ScienceResult sr = {0};
        CalcStatus s = calc_science(SciLog, q, &sr);
        if(s != CalcOk) return s;
        r = (id == 25 ? 20 : 10) * sr.value[0];
        break;
    }
    case 27: {
        if(a == 0 || b == 0) return CalcDomain;
        double q[3] = {1000 * a / b, 0, 0};
        ScienceResult sr = {0};
        CalcStatus s = calc_science(SciSqrt, q, &sr);
        if(s != CalcOk) return s;
        r = 2 * sr.value[0];
        break;
    }
    case 28: {
        if(a <= 0 || c < -50 || c > 60) return CalcDomain;
        double speed = sound_speed(c);
        if(b <= -speed || b >= speed) return CalcDomain;
        // Stationary receiver, moving source, subsonic radial motion.
        r = a * (speed / (speed - b));
        break;
    }
    case 29: {
        if(a <= 0 || b <= -LIGHT_SPEED || b >= LIGHT_SPEED) return CalcDomain;
        // One-way longitudinal relativistic Doppler. Rationalized difference
        // avoids subtracting two nearly equal frequencies at everyday speeds.
        double beta = b / LIGHT_SPEED;
        double q[3] = {(1 + beta) / (1 - beta), 0, 0};
        ScienceResult sr = {0};
        CalcStatus s = calc_science(SciSqrt, q, &sr);
        if(s != CalcOk) return s;
        r = a * (2 * beta / ((1 - beta) * (sr.value[0] + 1)));
        break;
    }
    case 30:
    case 31:
    case 32:
        if(a <= 0) return CalcDomain;
        // Free-space wavelength; ideal element lengths, no end correction.
        r = LIGHT_SPEED / a / (id == 31 ? 4 : id == 32 ? 2 : 1);
        break;
    case 33:
        if(a < -50 || a > 60) return CalcDomain;
        r = sound_speed(a);
        break;
    case 34: // Water density approx. 1 kg/L; liquid water only.
        if(b <= 0) return CalcDomain;
        r = (a / b) * (c / 4186);
        break;
    case 35:
        if(a <= 0 || b <= 0) return CalcDomain;
        r = (b / a) * (((double)4186 / 60)) * c;
        break;
    case 36:
        if(a <= 0 || c <= 0) return CalcDomain;
        r = (a / c) * 4186 * b;
        break;
    case 37: // Air only, rho = 1.2 kg/m3, cp = 1005 J/(kg K).
        if(b <= 0) return CalcDomain;
        r = (a / b) * (c / 1206);
        break;
    case 38:
        if(a <= 0 || b <= 0) return CalcDomain;
        r = (b / a) * (((double)1206 / 60)) * c;
        break;
    case 39: // H is the total building heat-loss coefficient.
        r = a * b;
        break;
    case 40:
        r = a * (b / 3600);
        break;
    case 41: // Illustrative 80 W/m2, not building sizing guidance.
        r = a * 80;
        break;
    case 42:
        r = a * b;
        break;
    case 43: // Conductive loss through a surface.
        r = a * b * c;
        break;
    case 44: // Net heat already excludes losses; effective capacity in Wh/K.
        if(b <= 0) return CalcDomain;
        r = (a / b) * (c / 3600);
        break;
    case 45:
    case 46:
    case 47:
    case 48:
    case 49: {
        double beta = id == 45 ? a : b;
        if(!(beta >= 0 && beta < 1) || (id == 49 && a <= 0)) return CalcDomain;
        // (1-beta)*(1+beta) avoids cancellation in 1-beta^2 near light speed.
        double args[3] = {(1 - beta) * (1 + beta), 0, 0};
        ScienceResult sr;
        CalcStatus st = calc_science(SciSqrt, args, &sr);
        if(st != CalcOk || !(sr.value[0] > 0)) return CalcRange;
        double root = sr.value[0];
        if(id == 45)
            r = 1 / root;
        else if(id == 46)
            r = a / root;
        else if(id == 47 || id == 48)
            r = a * root;
        else {
            // gamma-1 = beta^2/[root*(1+root)]; accurate even at small beta.
            double energy_per_kg =
                (LIGHT_SPEED * LIGHT_SPEED) * (beta * beta) / (root * (1 + root));
            r = a * energy_per_kg;
        }
        break;
    }
    default:
        return CalcSyntax;
    }
    if(!(r >= -MAX && r <= MAX)) return CalcRange;
    *result = r;
    return CalcOk;
}
CalcStatus lab_doppler_details(unsigned id, const double v[3], double* received, double* shift) {
    if((id != 28 && id != 29) || !v || !received || !shift) return CalcSyntax;
    double value = 0;
    CalcStatus s = lab_calculate(id, v, &value);
    if(s != CalcOk) return s;
    if(id == 28) {
        double speed = sound_speed(v[2]);
        *received = value;
        *shift = v[0] * (v[1] / (speed - v[1]));
    } else {
        *shift = value;
        *received = v[0] + value;
    }
    if(!(*received >= 0 && *received <= MAX && *shift >= -MAX && *shift <= MAX)) return CalcRange;
    return CalcOk;
}
static unsigned digit_value(char c) {
    if(c >= '0' && c <= '9') return (unsigned)(c - '0');
    if(c >= 'A' && c <= 'F') return (unsigned)(c - 'A' + 10);
    if(c >= 'a' && c <= 'f') return (unsigned)(c - 'a' + 10);
    return 99;
}
bool base_parse(const char* text, unsigned base, uint64_t* value) {
    if(!text || !value || !(*text) || (base != 2 && base != 10 && base != 16)) return false;
    uint64_t n = 0;
    unsigned len = 0;
    while(*text) {
        unsigned d = digit_value(*text++);
        if(++len >= BASE_CAP || d >= base || n > (UINT64_MAX - d) / base) return false;
        n = n * base + d;
    }
    *value = n;
    return true;
}
void base_format(uint64_t value, unsigned base, char out[BASE_CAP]) {
    const char* digits = "0123456789ABCDEF";
    char reverse[BASE_CAP];
    unsigned n = 0;
    if(base != 2 && base != 10 && base != 16) {
        out[0] = 0;
        return;
    }
    do {
        reverse[n++] = digits[value % base];
        value /= base;
    } while(value);
    for(unsigned i = 0; i < n; i++)
        out[i] = reverse[n - 1 - i];
    out[n] = 0;
}

CalcStatus smd_decode(const char* code, double* ohms) {
    if(!code || !ohms) return CalcSyntax;
    size_t n = strlen(code);
    if(n != 3 && n != 4) return CalcSyntax;
    bool decimal = false, seen_digit = false;
    double value = 0, place = (double)0.1L;
    for(unsigned i = 0; i < n; i++) {
        char c = code[i];
        if(c == 'R' || c == 'r') {
            if(decimal) return CalcSyntax;
            decimal = true;
            continue;
        }
        if(c < '0' || c > '9') return CalcSyntax;
        seen_digit = true;
        if(decimal) {
            value += (c - '0') * place;
            place /= 10;
        } else
            value = value * 10 + (c - '0');
    }
    if(!seen_digit) return CalcSyntax;
    if(decimal) {
        *ohms = value;
        return CalcOk;
    }
    // Last digit is a base-ten multiplier, previous digits significant.
    unsigned multiplier = (unsigned)(code[n - 1] - '0');
    unsigned significant = 0;
    for(unsigned i = 0; i < n - 1; i++)
        significant = 10 * significant + (unsigned)(code[i] - '0');
    value = significant;
    while(multiplier--)
        value *= 10;
    *ohms = value;
    return CalcOk;
}
void smd_format(double ohms, char out[CALC_OUT_CAP]) {
    const char* unit = " Ohm";
    double value = ohms;
    if(ohms >= 1000000000) {
        value = ohms / 1000000000;
        unit = " GOhm";
    } else if(ohms >= 1000000) {
        value = ohms / 1000000;
        unit = " MOhm";
    } else if(ohms >= 1000) {
        value = ohms / 1000;
        unit = " kOhm";
    } else if(ohms > 0 && ohms < 1) {
        value = ohms * 1000;
        unit = " mOhm";
    }
    calc_format(value, out);
    size_t n = strlen(out), m = strlen(unit);
    if(n + m < CALC_OUT_CAP) memcpy(out + n, unit, m + 1);
}

typedef struct {
    const char* names[3];
    double scale[3];
    unsigned count;
} UnitSpec;
static const UnitSpec unit_specs[] = {
    {{"", 0, 0}, {1, 0, 0}, 1},
    {{"V", "mV", "uV"}, {1, ((double)0.001L), ((double)0.000001L)}, 3},
    {{"mA", "A", "uA"}, {1, 1000, ((double)0.001L)}, 3},
    {{"ohm", "kOhm", "MOhm"}, {1, 1000, 1000000}, 3},
    {{"uF", "nF", "pF"}, {1, ((double)0.001L), ((double)0.000001L)}, 3},
    {{"Hz", "kHz", "MHz"}, {1, 1000, 1000000}, 3},
    {{"mH", "uH", "H"}, {1, ((double)0.001L), 1000}, 3},
    {{"ms", "us", "s"}, {1, ((double)0.001L), 1000}, 3},
    {{"W", "mW", "uW"}, {1, ((double)0.001L), ((double)0.000001L)}, 3},
    {{"mAh", "Ah", 0}, {1, 1000, 0}, 2},
    {{"m/s", "km/h", 0}, {1, ((double)1.0L / (double)3.6L), 0}, 2},
    {{"s", "min", "h"}, {1, 60, 3600}, 3},
    {{"c", "m/s", "km/s"}, {1, 1, 1}, 3},
};
LabUnitKind lab_unit_kind(const char* label) {
    if(!label) return LabUnitNone;
    if(strstr(label, "[V]")) return LabUnitVolt;
    if(strstr(label, "[mA]")) return LabUnitMilliamp;
    if(strstr(label, "[ohm]")) return LabUnitOhm;
    if(strstr(label, "[uF]")) return LabUnitMicrofarad;
    if(strstr(label, "[Hz]")) return LabUnitHertz;
    if(strstr(label, "[mH]")) return LabUnitMillihenry;
    if(strstr(label, "[ms]")) return LabUnitMillis;
    if(strstr(label, "[W]")) return LabUnitWatt;
    if(strstr(label, "[mAh]")) return LabUnitMilliampHour;
    if(strstr(label, "[c]")) return LabUnitBeta;
    if(strstr(label, "[m/s]")) return LabUnitSpeed;
    if(strstr(label, "[s]")) return LabUnitSeconds;
    return LabUnitNone;
}
unsigned lab_unit_count(LabUnitKind kind) {
    return kind <= LabUnitBeta ? unit_specs[kind].count : 1;
}
const char* lab_unit_name(LabUnitKind kind, unsigned index) {
    if(kind > LabUnitBeta || index >= unit_specs[kind].count) return "";
    return unit_specs[kind].names[index];
}
double lab_unit_scale(LabUnitKind kind, unsigned index, double value) {
    if(kind > LabUnitBeta || index >= unit_specs[kind].count) return value;
    if(kind == LabUnitBeta) {
        if(index == 1) return value / LIGHT_SPEED;
        if(index == 2) return value / (LIGHT_SPEED / 1000);
        return value;
    }
    return value * unit_specs[kind].scale[index];
}
CalcStatus cap_decode(const char* code, double* pf) {
    if(!code || strlen(code) != 3) return CalcSyntax;
    for(unsigned i = 0; i < 3; i++)
        if(code[i] < '0' || code[i] > '9') return CalcSyntax;
    return smd_decode(code, pf);
}
void cap_format(double pf, char out[CALC_OUT_CAP]) {
    const char* u = " pF";
    double v = pf;
    if(pf >= 1000000000) {
        v = pf / 1000000000;
        u = " mF";
    } else if(pf >= 1000000) {
        v = pf / 1000000;
        u = " uF";
    } else if(pf >= 1000) {
        v = pf / 1000;
        u = " nF";
    }
    calc_format(v, out);
    size_t n = strlen(out), m = strlen(u);
    if(n + m < CALC_OUT_CAP) memcpy(out + n, u, m + 1);
}
