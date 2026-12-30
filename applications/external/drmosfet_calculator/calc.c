#include "calc.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MAX_VALUE ((double)1e99L)
typedef struct {
    const char* p;
    CalcStatus error;
    unsigned depth;
} Parser;
static bool digit(char c) {
    return c >= '0' && c <= '9';
}
static double expression(Parser* p);
static double factor(Parser* p);
#define DCONST(x) ((double)x##L)
#define PI        DCONST(3.14159265358979323846)
#define LN2       DCONST(0.69314718055994530942)
#define LN10      DCONST(2.30258509299404568402)
static double absolute(double x) {
    return x < 0 ? -x : x;
}
static double root(double x) {
    if(x <= 0) return 0;
    double scale = 1;
    while(x >= 100) {
        x /= 100;
        scale *= 10;
    }
    while(x < 1) {
        x *= 100;
        scale /= 10;
    }
    double v = (x + 1) / 2;
    for(unsigned i = 0; i < 12; i++)
        v = (v + x / v) / 2;
    return v * scale;
}
static double cube_root(double x) {
    if(x == 0) return 0;
    bool neg = x < 0;
    if(neg) x = -x;
    double scale = 1;
    while(x >= 8) {
        x /= 8;
        scale *= 2;
    }
    while(x < 1) {
        x *= 8;
        scale /= 2;
    }
    double v = 2;
    for(unsigned i = 0; i < 10; i++)
        v = (2 * v + x / (v * v)) / 3;
    return neg ? -v * scale : v * scale;
}
static double natural_log(double x) {
    int e = 0;
    while(x >= 2) {
        x /= 2;
        e++;
    }
    while(x < 1) {
        x *= 2;
        e--;
    }
    double t = (x - 1) / (x + 1), term = t, sum = t;
    for(unsigned i = 3; i <= 59; i += 2) {
        term *= t * t;
        sum += term / i;
    }
    return 2 * sum + e * LN2;
}
static double exponential(double x) {
    int e = (int)(x / LN2);
    double r = x - e * LN2, v = 1, term = 1;
    for(unsigned i = 1; i <= 24; i++) {
        term *= r / i;
        v += term;
    }
    while(e > 0) {
        v *= 2;
        e--;
    }
    while(e < 0) {
        v /= 2;
        e++;
    }
    return v;
}
static double sin_degrees(double x) {
    x -= ((int32_t)(x / 360)) * 360;
    if(x > 180) x -= 360;
    if(x < -180) x += 360;
    double r = x * PI / 180, term = r, sum = r;
    for(unsigned i = 1; i <= 13; i++) {
        term *= -r * r / ((2 * i) * (2 * i + 1));
        sum += term;
    }
    if(absolute(sum) < DCONST(1e-14)) return 0;
    return sum;
}
static void space(Parser* p) {
    while(*p->p == ' ' || *p->p == '\t')
        p->p++;
}
static double checked(Parser* p, double v) {
    if(!(v <= MAX_VALUE && v >= -MAX_VALUE)) {
        p->error = CalcRange;
        return 0;
    }
    return v;
}
static double number(Parser* p) {
    double v = 0, fraction = ((double)0.1L);
    unsigned n = 0;
    while(digit(*p->p)) {
        v = v * 10 + (*p->p++ - '0');
        n++;
    }
    if(*p->p == '.') {
        p->p++;
        while(digit(*p->p)) {
            v += (*p->p++ - '0') * fraction;
            fraction *= ((double)0.1L);
            n++;
        }
    }
    if(!n) {
        p->error = CalcSyntax;
        return 0;
    }
    if(*p->p == 'e' || *p->p == 'E') {
        p->p++;
        int sign = 1, exponent = 0;
        if(*p->p == '+' || *p->p == '-') {
            if(*p->p == '-') sign = -1;
            p->p++;
        }
        if(!digit(*p->p)) {
            p->error = CalcSyntax;
            return 0;
        }
        while(digit(*p->p)) {
            if(exponent > 100) {
                p->error = CalcRange;
                return 0;
            }
            exponent = exponent * 10 + (*p->p++ - '0');
        }
        if(exponent > 100) {
            p->error = CalcRange;
            return 0;
        }
        while(exponent--)
            v = sign > 0 ? v * 10 : v / 10;
    }
    return checked(p, v);
}
static bool consume(Parser* p, char ch) {
    space(p);
    if(*p->p != ch) {
        if(p->error == CalcOk) p->error = CalcSyntax;
        return false;
    }
    p->p++;
    return true;
}
static double scientific_function(Parser* p) {
    char name[6] = {0};
    unsigned n = 0;
    while((*p->p >= 'a' && *p->p <= 'z') || (*p->p >= 'A' && *p->p <= 'Z') ||
          (n && digit(*p->p))) {
        if(n >= sizeof(name) - 1) {
            p->error = CalcSyntax;
            return 0;
        }
        name[n++] = *p->p++;
    }
    if(!strcmp(name, "pi")) return PI;
    if(!strcmp(name, "e")) return DCONST(2.71828182845904523536);
    if(!consume(p, '(')) return 0;
    double x = expression(p);
    if(p->error != CalcOk) return 0;
    if(!strcmp(name, "D") || !strcmp(name, "X1") || !strcmp(name, "X2")) {
        if(!consume(p, ',')) return 0;
        double b = expression(p);
        if(p->error != CalcOk || !consume(p, ',')) return 0;
        double cc = expression(p);
        if(p->error != CalcOk || !consume(p, ')')) return 0;
        double delta = b * b - 4 * x * cc;
        if(!strcmp(name, "D")) return checked(p, delta);
        if(x == 0 || delta < 0) {
            p->error = CalcDomain;
            return 0;
        }
        double sq = root(delta);
        // Numerically stable roots, ordered by explicit +/- formula.
        double y;
        bool plus = !strcmp(name, "X1");
        if((plus && b > 0) || (!plus && b < 0)) {
            double divisor = -b + (plus ? -sq : sq);
            y = divisor == 0 ? 0 : 2 * cc / divisor;
        } else
            y = (-b + (plus ? sq : -sq)) / (2 * x);
        return checked(p, y);
    }
    if(!consume(p, ')')) return 0;
    if(!strcmp(name, "sqrt")) {
        if(x < 0) {
            p->error = CalcDomain;
            return 0;
        }
        return checked(p, root(x));
    }
    if(!strcmp(name, "cbrt")) return checked(p, cube_root(x));
    if(!strcmp(name, "abs")) return absolute(x);
    if(!strcmp(name, "ln") || !strcmp(name, "log")) {
        if(x <= 0) {
            p->error = CalcDomain;
            return 0;
        }
        double l = natural_log(x);
        return !strcmp(name, "ln") ? l : l / LN10;
    }
    if(!strcmp(name, "sin") || !strcmp(name, "cos") || !strcmp(name, "tan")) {
        if(absolute(x) > DCONST(1e9)) {
            p->error = CalcRange;
            return 0;
        }
        double s = sin_degrees(x), co = sin_degrees(x + 90);
        if(!strcmp(name, "sin")) return s;
        if(!strcmp(name, "cos")) return co;
        if(absolute(co) < DCONST(1e-12)) {
            p->error = CalcDomain;
            return 0;
        }
        return checked(p, s / co);
    }
    p->error = CalcSyntax;
    return 0;
}
static double primary(Parser* p) {
    space(p);
    char c = *p->p;
    if(c == '(') {
        p->p++;
        double v = expression(p);
        if(p->error == CalcOk) consume(p, ')');
        return v;
    }
    if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return scientific_function(p);
    return number(p);
}
static double postfix(Parser* p) {
    double v = primary(p);
    while(p->error == CalcOk) {
        space(p);
        if(*p->p == '%') {
            p->p++;
            v /= 100;
        } else if(*p->p == '!') {
            p->p++;
            if(v < 0) {
                p->error = CalcDomain;
                return 0;
            }
            if(v > 69) {
                p->error = CalcRange;
                return 0;
            }
            unsigned n = (unsigned)v;
            if(v != n) {
                p->error = CalcDomain;
                return 0;
            }
            v = 1;
            for(unsigned k = 2; k <= n; k++)
                v *= k;
        } else
            break;
    }
    return v;
}
static double power_value(Parser* p, double a, double b) {
    if(a == 0) {
        if(b <= 0) {
            p->error = CalcDomain;
            return 0;
        }
        return 0;
    }
    double neg = 1;
    if(a < 0) {
        if(absolute(b) > DCONST(1e9)) {
            p->error = CalcRange;
            return 0;
        }
        int32_t n = (int32_t)b;
        if(b != n) {
            p->error = CalcDomain;
            return 0;
        }
        neg = (n % 2) ? -1 : 1;
        a = -a;
    }
    if(b >= -1000 && b <= 1000 && b == (int32_t)b) {
        unsigned n = (unsigned)absolute(b);
        double v = 1;
        if(b < 0) a = 1 / a;
        // Bound intermediates to avoid floating overflow.
        while(n--) {
            v *= a;
            if(!(v <= MAX_VALUE)) {
                p->error = CalcRange;
                return 0;
            }
            if(v == 0) break;
        }
        return neg * v;
    }
    double e = b * natural_log(a);
    if(e > 99 * LN10) {
        p->error = CalcRange;
        return 0;
    }
    if(e < -99 * LN10) return 0;
    return checked(p, neg * exponential(e));
}
static double factor(Parser* p) {
    space(p);
    if(p->error != CalcOk) return 0;
    if(++p->depth > 12) {
        p->error = CalcSyntax;
        --p->depth;
        return 0;
    }
    double v;
    char c = *p->p;
    if(c == '+' || c == '-') {
        p->p++;
        v = factor(p);
        if(c == '-') v = -v;
    } else {
        v = postfix(p);
        space(p);
        if(p->error == CalcOk && *p->p == '^') {
            p->p++;
            double rhs = factor(p);
            if(p->error == CalcOk) v = power_value(p, v, rhs);
        }
    }
    --p->depth;
    return v;
}
static double term(Parser* p) {
    double v = factor(p);
    while(p->error == CalcOk) {
        space(p);
        char op = *p->p;
        if(op != '*' && op != '/') break;
        p->p++;
        double rhs = factor(p);
        if(p->error != CalcOk) break;
        if(op == '/' && rhs == 0) {
            p->error = CalcDivZero;
            return 0;
        }
        v = checked(p, op == '*' ? v * rhs : v / rhs);
    }
    return v;
}
static double expression(Parser* p) {
    double v = term(p);
    while(p->error == CalcOk) {
        space(p);
        char op = *p->p;
        if(op != '+' && op != '-') break;
        p->p++;
        double rhs = term(p);
        if(p->error != CalcOk) break;
        v = checked(p, op == '+' ? v + rhs : v - rhs);
    }
    return v;
}
CalcStatus calc_eval(const char* expr, double* result) {
    if(!expr || !result || strlen(expr) >= CALC_EXPR_CAP) return CalcSyntax;
    Parser p = {expr, CalcOk, 0};
    double v = expression(&p);
    space(&p);
    if(p.error == CalcOk && *p.p) p.error = CalcSyntax;
    if(p.error == CalcOk) *result = v;
    return p.error;
}
const char* calc_error(CalcStatus s) {
    switch(s) {
    case CalcDivZero:
        return "DIV/0";
    case CalcRange:
        return "RANGE";
    case CalcSyntax:
        return "SYNTAX";
    case CalcDomain:
        return "DOMAIN";
    default:
        return "";
    }
}
// 9 significant decimal digits; fixed for ordinary pocket-calculator values,
// scientific for large/small magnitudes. No dependency on floating printf.
void calc_format(double v, char out[CALC_OUT_CAP]) {
    if(v == 0 || (v > -((double)1e-99L) && v < ((double)1e-99L))) {
        strcpy(out, "0");
        return;
    }
    if(!(v <= MAX_VALUE && v >= -MAX_VALUE)) {
        strcpy(out, "RANGE");
        return;
    }
    bool neg = v < 0;
    if(neg) v = -v;
    int e = 0;
    while(v >= 10) {
        v /= 10;
        e++;
    }
    while(v < 1) {
        v *= 10;
        e--;
    }
    uint32_t m = (uint32_t)(v * ((double)100000000.0L) + ((double)0.5L));
    if(m >= 1000000000U) {
        m /= 10;
        e++;
    }
    char sig[10];
    for(int i = 8; i >= 0; i--) {
        sig[i] = (char)('0' + m % 10);
        m /= 10;
    }
    sig[9] = 0;
    int n = 9;
    while(n > 1 && sig[n - 1] == '0')
        n--;
    char* q = out;
    if(neg) *q++ = '-';
    if(e >= 9 || e <= -5) {
        *q++ = sig[0];
        if(n > 1) {
            *q++ = '.';
            for(int i = 1; i < n; i++)
                *q++ = sig[i];
        }
        *q++ = 'e';
        *q++ = e < 0 ? '-' : '+';
        int a = e < 0 ? -e : e;
        if(a >= 10) *q++ = (char)('0' + a / 10);
        *q++ = (char)('0' + a % 10);
    } else if(e < 0) {
        *q++ = '0';
        *q++ = '.';
        for(int i = 0; i < (-e - 1); i++)
            *q++ = '0';
        for(int i = 0; i < n; i++)
            *q++ = sig[i];
    } else {
        for(int i = 0; i <= e; i++)
            *q++ = i < n ? sig[i] : '0';
        if(n > e + 1) {
            *q++ = '.';
            for(int i = e + 1; i < n; i++)
                *q++ = sig[i];
        }
    }
    *q = 0;
}

/* x^3 + p*x + q = 0. For D<0 the real roots are bracketed
   between the stationary points, after scaling by sqrt(-p/3). */
static double cubic_bisect(double lo, double hi, double k) {
    double flo = lo * (lo * lo - 3) + k;
    for(unsigned i = 0; i < 64; i++) {
        double mid = (lo + hi) / 2;
        double fm = mid * (mid * mid - 3) + k;
        if(fm == 0 || mid == lo || mid == hi) return mid;
        if((fm < 0) == (flo < 0)) {
            lo = mid;
            flo = fm;
        } else
            hi = mid;
    }
    return (lo + hi) / 2;
}
static CalcStatus cardano(double p, double q, ScienceResult* result) {
    double h = q / 2, t = p / 3;
    double d = h * h + t * t * t;
    if(!(d <= MAX_VALUE && d >= -MAX_VALUE)) return CalcRange;
    /* Round away cancellation error only at a repeated root. */
    double magnitude = h * h + absolute(t * t * t);
    if(absolute(d) <= magnitude * DCONST(1e-14)) d = 0;
    result->value[0] = d;
    if(d < 0) {
        double s = root(-t);
        double k = ((q / s) / s) / s;
        result->value[1] = s * cubic_bisect(-2, -1, k);
        result->value[2] = s * cubic_bisect(-1, 1, k);
        result->value[3] = s * cubic_bisect(1, 2, k);
    } else if(d == 0) {
        double u = cube_root(-h);
        result->value[1] = -h; /* A = B */
        result->value[2] = 2 * u;
        result->value[3] = -u;
    } else {
        double sq = root(d);
        double a = -h + sq, b = -h - sq;
        double u, v;
        /* Avoid cancellation using u*v = -p/3. */
        if(absolute(a) >= absolute(b)) {
            u = cube_root(a);
            v = u != 0 ? -t / u : cube_root(b);
            b = v * v * v;
        } else {
            v = cube_root(b);
            u = v != 0 ? -t / v : cube_root(a);
            a = u * u * u;
        }
        result->value[1] = a;
        result->value[2] = b;
        double denom = u * u - u * v + v * v;
        result->value[3] = denom != 0 ? -q / denom : u + v;
    }
    for(unsigned i = 0; i < 4; i++)
        if(!(result->value[i] <= MAX_VALUE && result->value[i] >= -MAX_VALUE)) return CalcRange;
    result->count = 4;
    return CalcOk;
}

CalcStatus calc_science(ScienceKind kind, const double* args, ScienceResult* result) {
    if(!args || !result || kind >= SciCount) return CalcSyntax;
    result->count = 0;
    Parser p = {0, CalcOk, 0};
    double x = args[0], y = args[1], z = args[2], v = 0;
    if(!(x <= MAX_VALUE && x >= -MAX_VALUE && y <= MAX_VALUE && y >= -MAX_VALUE &&
         z <= MAX_VALUE && z >= -MAX_VALUE))
        return CalcRange;
    switch(kind) {
    case SciQuadratic: {
        if(x == 0) return CalcDomain;
        double d = y * y - 4 * x * z;
        if(!(d <= MAX_VALUE && d >= -MAX_VALUE)) return CalcRange;
        result->value[0] = d;
        result->count = 1;
        if(d < 0) return CalcOk;
        double s = root(d);
        double plus = y > 0 ? ((-y - s) == 0 ? 0 : 2 * z / (-y - s)) : (-y + s) / (2 * x);
        double minus = y < 0 ? ((-y + s) == 0 ? 0 : 2 * z / (-y + s)) : (-y - s) / (2 * x);
        result->value[1] = checked(&p, plus);
        result->value[2] = checked(&p, minus);
        if(p.error != CalcOk) {
            result->count = 0;
            return p.error;
        }
        result->count = 3;
        return CalcOk;
    }
    case SciQuadraticDelta:
    case SciQuadraticVertex:
    case SciQuadraticAxis:
    case SciQuadraticValue: {
        if(x == 0) return CalcDomain;
        if(kind == SciQuadraticDelta)
            v = y * y - 4 * x * z;
        else if(kind == SciQuadraticValue) {
            double t = args[3];
            if(!(t <= MAX_VALUE && t >= -MAX_VALUE)) return CalcRange;
            v = (x * t + y) * t + z;
        } else {
            double pvertex = (-y / x) / 2;
            if(kind == SciQuadraticAxis)
                v = pvertex;
            else {
                result->value[0] = checked(&p, pvertex);
                result->value[1] = checked(&p, z + (y / 2) * pvertex);
                if(p.error != CalcOk) return p.error;
                result->count = 2;
                return CalcOk;
            }
        }
        break;
    }
    case SciCardano:
        return cardano(x, y, result);
    case SciLcm: {
        if(x <= 0 || y <= 0) return CalcDomain;
        if(x > 1000000 || y > 1000000) return CalcRange;
        uint32_t a = (uint32_t)x, b = (uint32_t)y;
        if(x != a || y != b) return CalcDomain;
        uint32_t u = a, w = b;
        while(w) {
            uint32_t rem = u % w;
            u = w;
            w = rem;
        }
        uint64_t l = (uint64_t)(a / u) * b;
        result->value[0] = (double)l;
        result->value[1] = (double)(l / a);
        result->value[2] = (double)(l / b);
        result->count = 3;
        return CalcOk;
    }
    case SciFactorial:
        if(x < 0) return CalcDomain;
        if(x > 69) return CalcRange;
        if(x != (unsigned)x) return CalcDomain;
        v = 1;
        for(unsigned i = 2; i <= (unsigned)x; i++)
            v *= i;
        break;
    case SciPower:
        v = power_value(&p, x, y);
        break;
    case SciSqrt:
        if(x < 0) return CalcDomain;
        v = root(x);
        break;
    case SciCbrt:
        v = cube_root(x);
        break;
    case SciSin:
    case SciCos:
    case SciTan: {
        if(absolute(x) > DCONST(1e9)) return CalcRange;
        double s = sin_degrees(x), c = sin_degrees(x + 90);
        if(kind == SciSin)
            v = s;
        else if(kind == SciCos)
            v = c;
        else {
            if(absolute(c) < DCONST(1e-12)) return CalcDomain;
            v = s / c;
        }
        break;
    }
    case SciLn:
    case SciLog:
        if(x <= 0) return CalcDomain;
        v = natural_log(x);
        if(kind == SciLog) v /= LN10;
        break;
    case SciAbs:
        v = absolute(x);
        break;
    case SciPercent:
        v = x / 100;
        break;
    case SciReciprocal:
        if(x == 0) return CalcDivZero;
        v = 1 / x;
        break;
    case SciPi:
        v = PI;
        break;
    case SciE:
        v = DCONST(2.71828182845904523536);
        break;
    default:
        return CalcSyntax;
    }
    v = checked(&p, v);
    if(p.error != CalcOk) return p.error;
    result->value[0] = v;
    result->count = 1;
    return CalcOk;
}
