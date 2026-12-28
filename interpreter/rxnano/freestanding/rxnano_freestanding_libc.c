/*
 * cREXX License (MIT)
 *
 * Self-contained freestanding support library for rxnano bare-metal MCU
 * (ARM Cortex-M0+/M3/M4/M7, 32-bit RISC-V) and freestanding wasm32 builds.
 * Contains zero mutable globals and zero OS/heap dependencies.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include "string.h"
#include "stdio.h"
#include "stdlib.h"
#include "math.h"

void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d < s || d >= s + n) {
        while (n--) *d++ = *s++;
    } else {
        d += n; s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    while (n--) *d++ = (unsigned char)c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;
    while (n--) {
        if (*pa != *pb) return (int)*pa - (int)*pb;
        pa++; pb++;
    }
    return 0;
}

void *memchr(const void *s, int c, size_t n) {
    const unsigned char *p = (const unsigned char *)s;
    unsigned char uc = (unsigned char)c;
    while (n--) {
        if (*p == uc) return (void *)p;
        p++;
    }
    return NULL;
}

size_t strlen(const char *s) {
    const char *p = s;
    while (*p) p++;
    return (size_t)(p - s);
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    while (n-- > 0u) {
        if (*a != *b || !*a) return (int)(unsigned char)*a - (int)(unsigned char)*b;
        a++; b++;
    }
    return 0;
}

char *strchr(const char *s, int c) {
    char ch = (char)c;
    while (*s) {
        if (*s == ch) return (char *)s;
        s++;
    }
    return (ch == '\0') ? (char *)s : NULL;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    char ch = (char)c;
    while (*s) {
        if (*s == ch) last = s;
        s++;
    }
    return (ch == '\0') ? (char *)s : (char *)last;
}

static void fmt_ch(char **out, char *end, char c) {
    if (*out < end) *(*out)++ = c;
    else (*out)++;
}

static void fmt_u64(char **out, char *end, uint64_t v, int sign_ch) {
    char tmp[24];
    int n = 0;
    if (sign_ch) fmt_ch(out, end, (char)sign_ch);
    do { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v > 0u);
    while (n-- > 0) fmt_ch(out, end, tmp[n]);
}

static void fmt_f64_g(char **out, char *end, double dv, int prec) {
    char digits[24];
    int exp10 = 0, i, last_nz;
    uint64_t scaled;
    double p10 = 1.0;

    if (isnan(dv)) { const char *s = "nan"; while (*s) fmt_ch(out, end, *s++); return; }
    if (isinf(dv)) {
        const char *s = (dv < 0.0) ? "-inf" : "inf";
        while (*s) fmt_ch(out, end, *s++);
        return;
    }
    if (dv < 0.0) { fmt_ch(out, end, '-'); dv = -dv; }
    if (dv == 0.0) { fmt_ch(out, end, '0'); return; }
    if (prec < 1) prec = 6;
    if (prec > 17) prec = 17;

    while (dv >= 10.0) { dv *= 0.1; exp10++; }
    while (dv < 1.0)   { dv *= 10.0; exp10--; }

    for (i = 1; i < prec; i++) p10 *= 10.0;
    scaled = (uint64_t)(dv * p10 + 0.5);
    if (scaled >= (uint64_t)(p10 * 10.0)) {
        scaled /= 10u;
        exp10++;
    }
    for (i = prec - 1; i >= 0; i--) {
        digits[i] = (char)('0' + (scaled % 10u));
        scaled /= 10u;
    }
    last_nz = prec - 1;
    while (last_nz > 0 && digits[last_nz] == '0') last_nz--;

    if (exp10 >= -4 && exp10 < prec) {
        if (exp10 < 0) {
            int z;
            fmt_ch(out, end, '0');
            fmt_ch(out, end, '.');
            for (z = 1; z < -exp10; z++) fmt_ch(out, end, '0');
            for (i = 0; i <= last_nz; i++) fmt_ch(out, end, digits[i]);
        } else {
            for (i = 0; i <= exp10; i++) {
                fmt_ch(out, end, (i <= last_nz) ? digits[i] : '0');
            }
            if (last_nz > exp10) {
                fmt_ch(out, end, '.');
                for (i = exp10 + 1; i <= last_nz; i++) fmt_ch(out, end, digits[i]);
            }
        }
    } else {
        int ae = (exp10 < 0) ? -exp10 : exp10;
        fmt_ch(out, end, digits[0]);
        if (last_nz > 0) {
            fmt_ch(out, end, '.');
            for (i = 1; i <= last_nz; i++) fmt_ch(out, end, digits[i]);
        }
        fmt_ch(out, end, 'e');
        fmt_ch(out, end, (exp10 < 0) ? '-' : '+');
        if (ae < 10) fmt_ch(out, end, '0');
        fmt_u64(out, end, (uint64_t)ae, 0);
    }
}

int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    char *out = buf;
    char *end = cap ? (buf + cap - 1u) : buf;
    while (*fmt) {
        if (*fmt != '%') {
            fmt_ch(&out, end, *fmt++);
            continue;
        }
        fmt++;
        {
            int plus_sign = 0, is_long = 0, prec = 6;
            if (*fmt == '+') { plus_sign = 1; fmt++; }
            if (*fmt == '.') {
                prec = 0;
                fmt++;
                while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; }
            }
            while (*fmt == 'l') { is_long++; fmt++; }
            if (*fmt == 's') {
                const char *s = va_arg(ap, const char *);
                if (!s) s = "(null)";
                while (*s) fmt_ch(&out, end, *s++);
            } else if (*fmt == 'c') {
                int ch = va_arg(ap, int);
                fmt_ch(&out, end, (char)ch);
            } else if (*fmt == 'u') {
                uint64_t v = (is_long >= 2) ? va_arg(ap, unsigned long long)
                           : (is_long == 1 ? (uint64_t)va_arg(ap, unsigned long)
                                           : (uint64_t)va_arg(ap, unsigned int));
                fmt_u64(&out, end, v, 0);
            } else if (*fmt == 'd') {
                int64_t sv = (is_long >= 2) ? va_arg(ap, long long)
                           : (is_long == 1 ? (int64_t)va_arg(ap, long)
                                           : (int64_t)va_arg(ap, int));
                uint64_t uv = (sv < 0) ? (UINT64_C(0) - (uint64_t)sv) : (uint64_t)sv;
                fmt_u64(&out, end, uv, (sv < 0) ? '-' : (plus_sign ? '+' : 0));
            } else if (*fmt == 'g') {
                double dv = va_arg(ap, double);
                fmt_f64_g(&out, end, dv, prec);
            }
            if (*fmt) fmt++;
        }
    }
    if (cap > 0u) {
        if (out < buf + cap) *out = '\0';
        else buf[cap - 1u] = '\0';
    }
    return (int)(out - buf);
}

int snprintf(char *buf, size_t cap, const char *fmt, ...) {
    int r;
    va_list ap;
    va_start(ap, fmt);
    r = vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    return r;
}

double strtod(const char *s, char **endptr) {
    const char *p = s;
    int neg = 0, seen = 0;
    double val = 0.0, frac = 0.1;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '-' || *p == '+') { neg = (*p == '-'); p++; }
    if ((p[0] == 'i' || p[0] == 'I') && (p[1] == 'n' || p[1] == 'N') && (p[2] == 'f' || p[2] == 'F')) {
        p += 3;
        if (endptr) *endptr = (char *)p;
        return neg ? (-1.0 / 0.0) : (1.0 / 0.0);
    }
    if ((p[0] == 'n' || p[0] == 'N') && (p[1] == 'a' || p[1] == 'A') && (p[2] == 'n' || p[2] == 'N')) {
        p += 3;
        if (endptr) *endptr = (char *)p;
        return 0.0 / 0.0;
    }
    while (*p >= '0' && *p <= '9') { seen = 1; val = val * 10.0 + (*p - '0'); p++; }
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') { seen = 1; val += (*p - '0') * frac; frac *= 0.1; p++; }
    }
    if (seen && (*p == 'e' || *p == 'E')) {
        int eneg = 0, ev = 0;
        const char *ep = p + 1;
        if (*ep == '-' || *ep == '+') { eneg = (*ep == '-'); ep++; }
        if (*ep >= '0' && *ep <= '9') {
            p = ep;
            while (*p >= '0' && *p <= '9') {
                if (ev < 1000) ev = ev * 10 + (*p - '0');
                p++;
            }
            while (ev-- > 0) val = eneg ? (val * 0.1) : (val * 10.0);
        }
    }
    if (endptr) *endptr = (char *)(seen ? p : s);
    return neg ? -val : val;
}

int sscanf(const char *str, const char *fmt, ...) {
    va_list ap;
    double *out_d;
    char *ep = NULL;
    (void)fmt;
    va_start(ap, fmt);
    out_d = va_arg(ap, double *);
    va_end(ap);
    *out_d = strtod(str, &ep);
    return (ep && ep != str) ? 1 : 0;
}

double trunc(double x) {
    if (x >= 9007199254740992.0 || x <= -9007199254740992.0 || isnan(x) || isinf(x)) return x;
    return (double)(int64_t)x;
}

double floor(double x) {
    double t = trunc(x);
    return (x < t) ? (t - 1.0) : t;
}

double fmod(double x, double y) {
    if (y == 0.0) return 0.0 / 0.0;
    return x - trunc(x / y) * y;
}

double pow(double x, double y) {
    int64_t yi = (int64_t)y;
    if ((double)yi == y) {
        double r = 1.0;
        int neg = yi < 0;
        uint64_t e = neg ? (uint64_t)(-yi) : (uint64_t)yi;
        while (e > 0u) { if (e & 1u) r *= x; x *= x; e >>= 1u; }
        return neg ? (1.0 / r) : r;
    }
    return x;
}
