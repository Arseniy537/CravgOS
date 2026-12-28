/* apps/lx_rt_math.h - Native Ring 3 IEEE-754 hardware float/double libm for Linux x86_64 binaries */
#ifndef LX_RT_MATH_H
#define LX_RT_MATH_H

#include "lx_rt_sys.h"

static inline double lx_fabs(double x) { return x < 0.0 ? -x : x; }
static inline double lx_sqrt(double x) {
    if (x <= 0.0) return 0.0;
    double r;
    __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x));
    return r;
}

static const double LX_PI      = 3.14159265358979323846;
static const double LX_HALF_PI = 1.57079632679489661923;
static const double LX_TWO_PI  = 6.28318530717958647692;
static const double LX_LN2     = 0.69314718055994530942;
static const double LX_LN10    = 2.30258509299404568402;

static double lx_floor(double x) {
    int64_t i = (int64_t)x;
    return (x < (double)i) ? (double)(i - 1) : (double)i;
}

EXP double sin(double x) {
    if (x != x) return x;
    double k = lx_floor((x + LX_PI) / LX_TWO_PI);
    x -= k * LX_TWO_PI;
    if (x > LX_HALF_PI) x = LX_PI - x;
    else if (x < -LX_HALF_PI) x = -LX_PI - x;
    double x2 = x * x;
    double term = x, sum = x;
    for (int i = 1; i <= 9; i++) {
        term = -term * x2 / (double)((2 * i) * (2 * i + 1));
        sum += term;
    }
    return sum;
}

EXP double cos(double x) {
    return sin(x + LX_HALF_PI);
}

EXP float cosf(float x) {
    return (float)cos((double)x);
}

EXP void sincosf(float x, float *s, float *c) {
    if (s) *s = (float)sin((double)x);
    if (c) *c = (float)cos((double)x);
}

EXP double tan(double x) {
    double c = cos(x);
    if (lx_fabs(c) < 1e-15) return (sin(x) >= 0.0) ? 1e15 : -1e15;
    return sin(x) / c;
}

EXP double atan(double x) {
    if (x != x) return x;
    int neg = 0, inv = 0;
    if (x < 0.0) { neg = 1; x = -x; }
    if (x > 1.0) { inv = 1; x = 1.0 / x; }
    /* Range reduce to <= tan(pi/12) using atan(x) = pi/6 + atan((sqrt(3)*x - 1)/(sqrt(3) + x)) */
    double add = 0.0;
    if (x > 0.2679491924311227) {
        static const double SQRT3 = 1.73205080756887729352;
        x = (SQRT3 * x - 1.0) / (SQRT3 + x);
        add = 0.52359877559829887308; /* pi / 6 */
    }
    double x2 = x * x;
    double term = x, sum = x;
    for (int i = 1; i <= 11; i++) {
        term = -term * x2;
        sum += term / (double)(2 * i + 1);
    }
    double res = add + sum;
    if (inv) res = LX_HALF_PI - res;
    return neg ? -res : res;
}

EXP float atanf(float x) { return (float)atan((double)x); }

EXP double atan2(double y, double x) {
    if (x > 0.0) return atan(y / x);
    if (x < 0.0 && y >= 0.0) return atan(y / x) + LX_PI;
    if (x < 0.0 && y < 0.0)  return atan(y / x) - LX_PI;
    if (y > 0.0) return LX_HALF_PI;
    if (y < 0.0) return -LX_HALF_PI;
    return 0.0;
}

EXP float atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }

EXP double asin(double x) {
    if (x >= 1.0) return LX_HALF_PI;
    if (x <= -1.0) return -LX_HALF_PI;
    return atan2(x, lx_sqrt(1.0 - x * x));
}

EXP double acos(double x) {
    if (x >= 1.0) return 0.0;
    if (x <= -1.0) return LX_PI;
    return LX_HALF_PI - asin(x);
}

EXP double exp(double x) {
    if (x != x) return x;
    if (x > 709.0) return 1.7976931348623157e308;
    if (x < -745.0) return 0.0;
    int64_t k = (int64_t)(x / LX_LN2 + (x >= 0.0 ? 0.5 : -0.5));
    double r = x - (double)k * LX_LN2;
    double term = 1.0, sum = 1.0;
    for (int i = 1; i <= 16; i++) {
        term = term * r / (double)i;
        sum += term;
    }
    /* Multiply by 2^k via IEEE-754 exponent bits */
    if (k < -1022) {
        sum *= 2.2250738585072014e-308;
        k += 1022;
    }
    union { double d; uint64_t u; } s;
    s.u = ((uint64_t)(k + 1023)) << 52;
    return sum * s.d;
}

EXP double log(double x) {
    if (x <= 0.0) return -1.0 / 0.0;
    if (x != x) return x;
    union { double d; uint64_t u; } v;
    v.d = x;
    int64_t e = (int64_t)((v.u >> 52) & 0x7FFULL) - 1023;
    v.u = (v.u & 0x000FFFFFFFFFFFFFULL) | (1023ULL << 52);
    double m = v.d;
    if (m > 1.4142135623730951) { m *= 0.5; e++; }
    double t = (m - 1.0) / (m + 1.0);
    double t2 = t * t, term = t, sum = t;
    for (int i = 1; i <= 11; i++) {
        term *= t2;
        sum += term / (double)(2 * i + 1);
    }
    return 2.0 * sum + (double)e * LX_LN2;
}

EXP double log2(double x)  { return log(x) / LX_LN2; }
EXP double log10(double x) { return log(x) / LX_LN10; }

EXP double pow(double x, double y) {
    if (y == 0.0) return 1.0;
    if (x == 1.0) return 1.0;
    if (x == 0.0) return (y > 0.0) ? 0.0 : (1.0 / 0.0);
    int64_t yi = (int64_t)y;
    if ((double)yi == y && yi >= -64 && yi <= 64) {
        double r = 1.0, b = x;
        int64_t e = yi < 0 ? -yi : yi;
        while (e > 0) {
            if (e & 1) r *= b;
            b *= b;
            e >>= 1;
        }
        return yi < 0 ? 1.0 / r : r;
    }
    if (x < 0.0) {
        double ax = exp(y * log(-x));
        return ((double)yi == y && (yi & 1)) ? -ax : ax;
    }
    return exp(y * log(x));
}

EXP float powf(float x, float y) { return (float)pow((double)x, (double)y); }

EXP double sinh(double x) { double e = exp(x); return 0.5 * (e - 1.0 / e); }
EXP double cosh(double x) { double e = exp(x); return 0.5 * (e + 1.0 / e); }
EXP double tanh(double x) {
    if (x > 20.0) return 1.0;
    if (x < -20.0) return -1.0;
    double e2 = exp(2.0 * x);
    return (e2 - 1.0) / (e2 + 1.0);
}
EXP double asinh(double x) { return log(x + lx_sqrt(x * x + 1.0)); }
EXP double acosh(double x) { return (x < 1.0) ? 0.0 : log(x + lx_sqrt(x * x - 1.0)); }
EXP double atanh(double x) { return 0.5 * log((1.0 + x) / (1.0 - x)); }

#endif
