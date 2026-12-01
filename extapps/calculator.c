// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

/*
 * Calculator: Standard (left to right, like a pocket calculator),
 * Scientific (precedence, brackets, functions, degrees/radians/grads) and
 * Programmer (32-bit integers in hex, decimal, octal or binary; And, Or,
 * Xor, Not, shifts). View picks one; it is remembered.
 *
 * The maths is the x87's (fsin, fyl2x, f2xm1...): without a coprocessor
 * the kernel's emulator (lib/fpu_emu.c) runs it, slower, same results.
 */

#include "extapps/shim.h"
#include "lib/cpu.h"

#define BTN_W 22
#define BTN_H 14
#define BTN_PAD 2
#define BTN_X 4

#define MAX_DISPLAY 34
#define STACK 24
#define MAX_BTNS 64

enum { M_STD, M_SCI, M_PROG, MODES };
enum { ANG_DEG, ANG_RAD, ANG_GRAD };

enum {
    A_DOT = 16,
    A_ADD,
    A_SUB,
    A_MUL,
    A_DIV,
    A_EQ,
    A_CLEAR,
    A_CE,
    A_SIGN,
    A_PCT,
    A_BACK,
    A_OPEN,
    A_CLOSE,
    A_POW, /* x^y */
    A_MOD,
    A_SIN,
    A_COS,
    A_TAN,
    A_SQR, /* x^2 */
    A_SQRT,
    A_INV1, /* 1/x */
    A_LN,   /* (Inv: e^x) */
    A_LOG,  /* (Inv: 10^x) */
    A_EXP,  /* e^x */
    A_FACT,
    A_PI,
    A_E,
    A_INV,   /* the Inv toggle */
    A_ANGLE, /* Deg -> Rad -> Grad */
    A_AND,
    A_OR,
    A_XOR,
    A_NOT,
    A_LSH,
    A_RSH,
    A_HEX,
    A_DEC,
    A_OCT,
    A_BIN,
};
#define OP_INV 0x80

typedef struct {
    const char *label;
    uint8_t col, row, span;
    uint8_t bg;
    uint8_t act;
} btn_def_t;

typedef struct {
    window *win;
    control *lcd, *info;
    control *btn[MAX_BTNS];
    int nbtn;
    int mode;

    char display[MAX_DISPLAY + 1];
    int display_len;
    bool fresh;
    bool error;

    double val[STACK];
    uint8_t op[STACK];
    int nval, nop;

    bool inv;
    int angle;
    int base; /* Programmer: 16, 10, 8, 2 */
    char view[MODES][16];
    bool after_op; /* the last key */
} calc_t;

app_descriptor calculator_app;

#define FN DARK_GRAY
#define OP LIGHT_BLUE
#define NUM LIGHT_GRAY

static const btn_def_t STD[] = {
    {"C", 0, 0, 1, FN, A_CLEAR}, {"+/-", 1, 0, 1, FN, A_SIGN},
    {"%", 2, 0, 1, FN, A_PCT},   {"/", 3, 0, 1, OP, A_DIV},
    {"7", 0, 1, 1, NUM, 7},      {"8", 1, 1, 1, NUM, 8},
    {"9", 2, 1, 1, NUM, 9},      {"*", 3, 1, 1, OP, A_MUL},
    {"4", 0, 2, 1, NUM, 4},      {"5", 1, 2, 1, NUM, 5},
    {"6", 2, 2, 1, NUM, 6},      {"-", 3, 2, 1, OP, A_SUB},
    {"1", 0, 3, 1, NUM, 1},      {"2", 1, 3, 1, NUM, 2},
    {"3", 2, 3, 1, NUM, 3},      {"+", 3, 3, 1, OP, A_ADD},
    {"0", 0, 4, 2, NUM, 0},      {".", 2, 4, 1, NUM, A_DOT},
    {"=", 3, 4, 1, RED, A_EQ},
};

static const btn_def_t SCI[] = {
    {"Inv", 0, 0, 1, FN, A_INV},   {"Deg", 1, 0, 1, FN, A_ANGLE},
    {"Mod", 2, 0, 1, OP, A_MOD},   {"(", 3, 0, 1, FN, A_OPEN},
    {")", 4, 0, 1, FN, A_CLOSE},   {"CE", 5, 0, 1, FN, A_CE},
    {"C", 6, 0, 1, FN, A_CLEAR},   {"sin", 0, 1, 1, FN, A_SIN},
    {"x^2", 1, 1, 1, FN, A_SQR},   {"x^y", 2, 1, 1, OP, A_POW},
    {"7", 3, 1, 1, NUM, 7},        {"8", 4, 1, 1, NUM, 8},
    {"9", 5, 1, 1, NUM, 9},        {"/", 6, 1, 1, OP, A_DIV},
    {"cos", 0, 2, 1, FN, A_COS},   {"sqrt", 1, 2, 1, FN, A_SQRT},
    {"1/x", 2, 2, 1, FN, A_INV1},  {"4", 3, 2, 1, NUM, 4},
    {"5", 4, 2, 1, NUM, 5},        {"6", 5, 2, 1, NUM, 6},
    {"*", 6, 2, 1, OP, A_MUL},     {"tan", 0, 3, 1, FN, A_TAN},
    {"ln", 1, 3, 1, FN, A_LN},     {"n!", 2, 3, 1, FN, A_FACT},
    {"1", 3, 3, 1, NUM, 1},        {"2", 4, 3, 1, NUM, 2},
    {"3", 5, 3, 1, NUM, 3},        {"-", 6, 3, 1, OP, A_SUB},
    {"pi", 0, 4, 1, FN, A_PI},     {"log", 1, 4, 1, FN, A_LOG},
    {"e^x", 2, 4, 1, FN, A_EXP},   {"0", 3, 4, 1, NUM, 0},
    {"+/-", 4, 4, 1, NUM, A_SIGN}, {".", 5, 4, 1, NUM, A_DOT},
    {"+", 6, 4, 1, OP, A_ADD},     {"e", 0, 5, 1, FN, A_E},
    {"%", 1, 5, 1, FN, A_PCT},     {"<-", 2, 5, 1, FN, A_BACK},
    {"=", 3, 5, 4, RED, A_EQ},
};

static const btn_def_t PROG[] = {
    {"Hex", 0, 0, 1, FN, A_HEX}, {"Dec", 1, 0, 1, FN, A_DEC},
    {"Oct", 2, 0, 1, FN, A_OCT}, {"Bin", 3, 0, 1, FN, A_BIN},
    {"(", 4, 0, 1, FN, A_OPEN},  {")", 5, 0, 1, FN, A_CLOSE},
    {"CE", 6, 0, 1, FN, A_CE},   {"C", 7, 0, 1, FN, A_CLEAR},
    {"A", 0, 1, 1, NUM, 10},     {"B", 1, 1, 1, NUM, 11},
    {"And", 2, 1, 1, OP, A_AND}, {"Or", 3, 1, 1, OP, A_OR},
    {"7", 4, 1, 1, NUM, 7},      {"8", 5, 1, 1, NUM, 8},
    {"9", 6, 1, 1, NUM, 9},      {"/", 7, 1, 1, OP, A_DIV},
    {"C", 0, 2, 1, NUM, 12},     {"D", 1, 2, 1, NUM, 13},
    {"Xor", 2, 2, 1, OP, A_XOR}, {"Not", 3, 2, 1, FN, A_NOT},
    {"4", 4, 2, 1, NUM, 4},      {"5", 5, 2, 1, NUM, 5},
    {"6", 6, 2, 1, NUM, 6},      {"*", 7, 2, 1, OP, A_MUL},
    {"E", 0, 3, 1, NUM, 14},     {"F", 1, 3, 1, NUM, 15},
    {"Lsh", 2, 3, 1, OP, A_LSH}, {"Rsh", 3, 3, 1, OP, A_RSH},
    {"1", 4, 3, 1, NUM, 1},      {"2", 5, 3, 1, NUM, 2},
    {"3", 6, 3, 1, NUM, 3},      {"-", 7, 3, 1, OP, A_SUB},
    {"Mod", 0, 4, 1, OP, A_MOD}, {"+/-", 1, 4, 1, FN, A_SIGN},
    {"<-", 2, 4, 2, FN, A_BACK}, {"0", 4, 4, 2, NUM, 0},
    {"=", 6, 4, 1, RED, A_EQ},   {"+", 7, 4, 1, OP, A_ADD},
};

static const struct {
    const btn_def_t *b;
    int n, cols, rows;
} LAYOUT[MODES] = {
    {STD, sizeof(STD) / sizeof(STD[0]), 4, 5},
    {SCI, sizeof(SCI) / sizeof(SCI[0]), 7, 6},
    {PROG, sizeof(PROG) / sizeof(PROG[0]), 8, 5},
};

// the x87's maths
static double x_sqrt(double x) {
    double r;
    __asm__("fsqrt" : "=t"(r) : "0"(x));
    return r;
}
static double x_sin(double x) {
    double r;
    __asm__("fsin" : "=t"(r) : "0"(x));
    return r;
}
static double x_cos(double x) {
    double r;
    __asm__("fcos" : "=t"(r) : "0"(x));
    return r;
}
static double x_tan(double x) {
    double r;
    __asm__("fptan\n\tfstp %%st(0)" : "=t"(r) : "0"(x));
    return r;
}
static double x_atan2(double y, double x) {
    double r;
    __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)");
    return r;
}
static double x_ln(double x) {
    double r;
    __asm__("fldln2\n\tfxch\n\tfyl2x" : "=t"(r) : "0"(x));
    return r;
}
static double x_log10(double x) {
    double r;
    __asm__("fldlg2\n\tfxch\n\tfyl2x" : "=t"(r) : "0"(x));
    return r;
}

static double x_exp2(double x) {
    double r;
    __asm__("fld %%st(0)\n\t"
            "frndint\n\t"
            "fsubr %%st(0), %%st(1)\n\t"
            "fxch\n\t"
            "f2xm1\n\t"
            "fld1\n\t"
            "faddp\n\t"
            "fscale\n\t"
            "fstp %%st(1)"
            : "=t"(r)
            : "0"(x));
    return r;
}
static double x_pi(void) {
    double r;
    __asm__("fldpi" : "=t"(r));
    return r;
}
#define LOG2E 1.4426950408889634
#define LOG2_10 3.3219280948873622
static double x_exp(double x) { return x_exp2(x * LOG2E); }

static bool bad(double v) { return v != v || v > 1e300 || v < -1e300; }
static double whole(double v) {
    double r;
    __asm__("frndint" : "=t"(r) : "0"(v));
    return r;
}
static double whole_trunc(double v) {
    double w = whole(v);
    if (v >= 0 && w > v)
        return w - 1;
    if (v < 0 && w < v)
        return w + 1;
    return w;
}

static double x_pow(double y, double x, bool *err) {
    if (y == 0) {
        *err = x <= 0;
        return 0;
    }
    if (y > 0)
        return x_exp2(x * x_ln(y) * LOG2E);
    if (whole(x) != x) {
        *err = true;
        return 0;
    }
    double r = x_exp2(x * x_ln(-y) * LOG2E);
    return whole(x / 2) == x / 2 ? r : -r;
}

// numbers as text
static double pow10i(int e) {
    double r = 1;
    for (int i = 0; i < (e < 0 ? -e : e); i++)
        r *= 10;
    return e < 0 ? 1 / r : r;
}

static void fmt_dec(double v, char *out, int sz) {
    if (v == 0) {
        snprintf(out, sz, "0");
        return;
    }
    char b[40];
    int k = 0;
    if (v < 0) {
        b[k++] = '-';
        v = -v;
    }
    int e = 0;
    while (v >= 10)
        v /= 10, e++;
    while (v < 1)
        v *= 10, e--;
    v += 5e-12;
    if (v >= 10)
        v /= 10, e++;
    char d[12];
    for (int i = 0; i < 12; i++) {
        int x = (int)v;
        d[i] = (char)('0' + x);
        v = (v - x) * 10;
    }
    int nd = 12;
    while (nd > 1 && d[nd - 1] == '0')
        nd--;
    if (e >= 12 || e < -6) {
        b[k++] = d[0];
        if (nd > 1) {
            b[k++] = '.';
            for (int i = 1; i < nd; i++)
                b[k++] = d[i];
        }
        b[k] = 0;
        snprintf(b + k, sizeof(b) - k, "e%c%d", e < 0 ? '-' : '+',
                 e < 0 ? -e : e);
    } else if (e < 0) {
        b[k++] = '0';
        b[k++] = '.';
        for (int i = -1; i > e; i--)
            b[k++] = '0';
        for (int i = 0; i < nd; i++)
            b[k++] = d[i];
        b[k] = 0;
    } else {
        for (int i = 0; i <= e; i++)
            b[k++] = i < nd ? d[i] : '0';
        if (nd > e + 1) {
            b[k++] = '.';
            for (int i = e + 1; i < nd; i++)
                b[k++] = d[i];
        }
        b[k] = 0;
    }
    snprintf(out, sz, "%s", b);
}

static double parse_dec(const char *p) {
    double v = 0;
    bool neg = *p == '-';
    if (neg)
        p++;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (*p++ - '0');
    if (*p == '.') {
        double f = 0.1;
        for (p++; *p >= '0' && *p <= '9'; p++, f /= 10)
            v += (*p - '0') * f;
    }
    if (*p == 'e') {
        p++;
        bool en = *p == '-';
        if (*p == '-' || *p == '+')
            p++;
        int e = 0;
        while (*p >= '0' && *p <= '9')
            e = e * 10 + (*p++ - '0');
        v *= pow10i(en ? -e : e);
    }
    return neg ? -v : v;
}

/* Programmer */
static void fmt_int(int32_t v, int base, char *out, int sz) {
    if (base == 10) {
        snprintf(out, sz, "%d", (int)v);
        return;
    }
    uint32_t u = (uint32_t)v;
    char b[36];
    int k = 0;
    do {
        uint32_t d = u % (uint32_t)base;
        b[k++] = (char)(d < 10 ? '0' + d : 'A' + d - 10);
        u /= (uint32_t)base;
    } while (u);
    int n = 0;
    while (k && n < sz - 1)
        out[n++] = b[--k];
    out[n] = 0;
}

static int32_t parse_int(const char *p, int base) {
    bool neg = *p == '-';
    if (neg)
        p++;
    uint32_t u = 0;
    for (; *p; p++) {
        int d = *p >= 'A' ? *p - 'A' + 10 : *p - '0';
        u = u * (uint32_t)base + (uint32_t)d;
    }
    return neg ? (int32_t)(0u - u) : (int32_t)u;
}

static int32_t to_i32(double v) {
    if (bad(v))
        return 0;
    v = whole_trunc(v);
    const double m = 4294967296.0;
    if (v >= 2147483648.0 || v < -2147483648.0)
        v -= whole_trunc(v / m) * m;
    if (v >= 2147483648.0)
        v -= m;
    if (v < -2147483648.0)
        v += m;
    return (int32_t)v;
}

// the display
static bool prog(const calc_t *s) { return s->mode == M_PROG; }

static void set_display(calc_t *s, const char *t) {
    snprintf(s->display, sizeof(s->display), "%s", t);
    s->display_len = (int)strlen(s->display);
}

static double value(const calc_t *s) {
    return prog(s) ? (double)parse_int(s->display, s->base)
                   : parse_dec(s->display);
}

static void fail(calc_t *s) {
    s->error = true;
    set_display(s, "Error");
}

/* result shown */
static void show_value(calc_t *s, double v) {
    if (bad(v)) {
        fail(s);
        return;
    }
    char b[MAX_DISPLAY + 1];
    if (prog(s))
        fmt_int(to_i32(v), s->base, b, sizeof(b));
    else
        fmt_dec(v, b, sizeof(b));
    set_display(s, b);
    s->fresh = true;
}

static void clear_all(calc_t *s) {
    s->nval = s->nop = 0;
    s->error = false;
    s->inv = false;
    s->after_op = false;
    set_display(s, "0");
    s->fresh = true;
}

// operators
static int prec(const calc_t *s, int op) {
    if (s->mode == M_STD)
        return 1;
    switch (op) {
    case A_OR:
        return 1;
    case A_XOR:
        return 2;
    case A_AND:
        return 3;
    case A_LSH:
    case A_RSH:
        return 4;
    case A_ADD:
    case A_SUB:
        return 5;
    case A_MUL:
    case A_DIV:
    case A_MOD:
        return 6;
    case A_POW:
        return 7;
    }
    return 0;
}

static double apply(calc_t *s, int op, double a, double b, bool inv) {
    if (prog(s)) {
        int32_t x = to_i32(a), y = to_i32(b);
        uint32_t ux = (uint32_t)x, uy = (uint32_t)y;
        switch (op) {
        case A_ADD:
            return (int32_t)(ux + uy);
        case A_SUB:
            return (int32_t)(ux - uy);
        case A_MUL:
            return (int32_t)(ux * uy);
        case A_DIV:
        case A_MOD:
            if (y == 0 || (x == (int32_t)0x80000000 && y == -1)) {
                fail(s);
                return 0;
            }
            return op == A_DIV ? x / y : x % y;
        case A_AND:
            return (int32_t)(ux & uy);
        case A_OR:
            return (int32_t)(ux | uy);
        case A_XOR:
            return (int32_t)(ux ^ uy);
        case A_LSH:
            return (int32_t)(ux << (uy & 31));
        case A_RSH:
            return x >> (uy & 31);
        }
        return b;
    }
    bool err = false;
    double r = b;
    switch (op) {
    case A_ADD:
        r = a + b;
        break;
    case A_SUB:
        r = a - b;
        break;
    case A_MUL:
        r = a * b;
        break;
    case A_DIV:
        err = b == 0;
        r = err ? 0 : a / b;
        break;
    case A_MOD:
        err = b == 0;
        r = err ? 0 : a - whole_trunc(a / b) * b;
        break;
    case A_POW:
        if (inv) {
            err = b == 0;
            r = err ? 0 : x_pow(a, 1 / b, &err);
        } else {
            r = x_pow(a, b, &err);
        }
        break;
    }
    if (err || bad(r)) {
        fail(s);
        return 0;
    }
    return r;
}

static void reduce_one(calc_t *s) {
    int op = s->op[--s->nop];
    double b = s->val[--s->nval];
    double a = s->val[s->nval - 1];
    s->val[s->nval - 1] = apply(s, op & ~OP_INV, a, b, (op & OP_INV) != 0);
}

static void reduce(calc_t *s, int level) {
    while (!s->error && s->nop && s->op[s->nop - 1] != A_OPEN && s->nval >= 2 &&
           prec(s, s->op[s->nop - 1] & ~OP_INV) >= level)
        reduce_one(s);
}

/* the number shown, onto the stack*/
static void push_value(calc_t *s) {
    if (s->nval < STACK)
        s->val[s->nval++] = value(s);
}

static void binary(calc_t *s, int op) {
    uint8_t code = (uint8_t)(op | (s->inv && op == A_POW ? OP_INV : 0));
    s->inv = false;

    if (s->after_op && s->nop && s->op[s->nop - 1] != A_OPEN) {
        s->op[s->nop - 1] = code;
        return;
    }
    push_value(s);
    reduce(s, prec(s, op) + (op == A_POW));
    if (s->error)
        return;
    if (s->nop < STACK)
        s->op[s->nop++] = code;
    show_value(s, s->val[s->nval - 1]);
}

static void equals(calc_t *s) {
    if (!s->nop)
        return;
    push_value(s);
    while (!s->error && s->nop) {
        if (s->op[s->nop - 1] == A_OPEN) {
            s->nop--;
            continue;
        }
        if (s->nval < 2)
            break;
        reduce_one(s);
    }
    if (!s->error)
        show_value(s, s->val[s->nval - 1]);
    s->nval = s->nop = 0;
}

static void close_bracket(calc_t *s) {
    int i = s->nop;
    while (i && s->op[i - 1] != A_OPEN)
        i--;
    if (!i)
        return;
    push_value(s);
    reduce(s, 0);
    if (s->error)
        return;
    s->nop--;
    show_value(s, s->val[--s->nval]);
}

// functions
static double to_rad(const calc_t *s, double v) {
    return s->angle == ANG_DEG    ? v * x_pi() / 180
           : s->angle == ANG_GRAD ? v * x_pi() / 200
                                  : v;
}
static double from_rad(const calc_t *s, double v) {
    return s->angle == ANG_DEG    ? v * 180 / x_pi()
           : s->angle == ANG_GRAD ? v * 200 / x_pi()
                                  : v;
}

static double tidy(double v) { return v < 1e-15 && v > -1e-15 ? 0 : v; }

static void function(calc_t *s, int act) {
    double x = value(s), r = 0;
    bool err = false, inv = s->inv;
    switch (act) {
    case A_SIN:
    case A_COS:
        if (inv) {
            if (x < -1 || x > 1) {
                err = true;
                break;
            }
            double c = x_sqrt(1 - x * x);
            r = from_rad(s, act == A_SIN ? x_atan2(x, c) : x_atan2(c, x));
        } else {
            double a = to_rad(s, x);
            r = tidy(act == A_SIN ? x_sin(a) : x_cos(a));
        }
        break;
    case A_TAN:
        if (inv) {
            r = from_rad(s, x_atan2(x, 1));
        } else if (tidy(x_cos(to_rad(s, x))) == 0) {
            err = true;
        } else {
            r = tidy(x_tan(to_rad(s, x)));
        }
        break;
    case A_SQR:
        if (!inv) {
            r = x * x;
            break;
        }
        __attribute__((fallthrough));
    case A_SQRT:
        err = x < 0;
        r = err ? 0 : x_sqrt(x);
        break;
    case A_INV1:
        err = x == 0;
        r = err ? 0 : 1 / x;
        break;
    case A_LN:
        if (inv)
            r = x_exp(x);
        else if (x <= 0)
            err = true;
        else
            r = x_ln(x);
        break;
    case A_LOG:
        if (inv)
            r = x_exp2(x * LOG2_10);
        else if (x <= 0)
            err = true;
        else
            r = x_log10(x);
        break;
    case A_EXP:
        r = x_exp(x);
        break;
    case A_FACT:
        if (x < 0 || x > 170 || whole(x) != x) {
            err = true;
            break;
        }
        r = 1;
        for (int i = 2; i <= (int)x; i++)
            r *= i;
        break;
    case A_PI:
        r = x_pi();
        break;
    case A_E:
        r = x_exp(1);
        break;
    case A_NOT:
        r = (double)~to_i32(x);
        break;
    case A_PCT:
        if (s->nval && s->nop &&
            ((s->op[s->nop - 1] & ~OP_INV) == A_ADD ||
             (s->op[s->nop - 1] & ~OP_INV) == A_SUB))
            r = s->val[s->nval - 1] * x / 100;
        else
            r = x / 100;
        break;
    }
    s->inv = false;
    if (err)
        fail(s);
    else
        show_value(s, r);
}

// typing a number
static int max_digits(const calc_t *s) {
    if (!prog(s))
        return 16;
    return s->base == 16 ? 8 : s->base == 8 ? 11 : s->base == 2 ? 32 : 10;
}

static void digit(calc_t *s, int d) {
    if (d >= (prog(s) ? s->base : 10))
        return;
    char c = (char)(d < 10 ? '0' + d : 'A' + d - 10);
    if (s->fresh) {
        char b[2] = {c, 0};
        set_display(s, b);
        s->fresh = false;
        return;
    }
    if (strchr(s->display, 'e'))
        return;
    int digits = 0;
    for (int i = 0; s->display[i]; i++)
        digits += s->display[i] != '-' && s->display[i] != '.';
    if (digits >= max_digits(s))
        return;
    if (prog(s) && s->base == 8 && digits == 10 && s->display[0] > '3')
        return;
    if (prog(s) && s->base == 10) {
        char b[MAX_DISPLAY + 2];
        snprintf(b, sizeof(b), "%s%c", s->display, c);
        double v = parse_dec(b);
        if (v > 2147483647.0 || v < -2147483648.0)
            return;
    }
    if (!strcmp(s->display, "0") || !strcmp(s->display, "-0")) {
        s->display[s->display_len - 1] = c;
        return;
    }
    s->display[s->display_len++] = c;
    s->display[s->display_len] = 0;
}

static void dot(calc_t *s) {
    if (prog(s))
        return;
    if (s->fresh) {
        set_display(s, "0.");
        s->fresh = false;
        return;
    }
    if (strchr(s->display, '.') || strchr(s->display, 'e'))
        return;
    if (s->display_len < MAX_DISPLAY) {
        s->display[s->display_len++] = '.';
        s->display[s->display_len] = 0;
    }
}

static void back(calc_t *s) {
    if (s->fresh)
        return;
    if (s->display_len > 1 && !(s->display_len == 2 && s->display[0] == '-')) {
        s->display[--s->display_len] = 0;
    } else {
        set_display(s, "0");
        s->fresh = true;
    }
}

static void negate(calc_t *s) {
    if (prog(s)) {
        bool fresh = s->fresh;
        show_value(s, (double)(int32_t)(0u - (uint32_t)to_i32(value(s))));
        s->fresh = fresh;
        return;
    }
    if (!strcmp(s->display, "0"))
        return;
    char b[MAX_DISPLAY + 2];
    if (s->display[0] == '-')
        snprintf(b, sizeof(b), "%s", s->display + 1);
    else
        snprintf(b, sizeof(b), "-%s", s->display);
    set_display(s, b);
}

static void set_base(calc_t *s, int base) {
    int32_t v = parse_int(s->display, s->base);
    s->base = base;
    show_value(s, v);
}

static void press(calc_t *s, int act) {
    if (s->error && act != A_CLEAR && act != A_CE)
        return;
    bool was_op = s->after_op;
    s->after_op = false;
    if (act < 16) {
        digit(s, act);
        return;
    }
    switch (act) {
    case A_DOT:
        dot(s);
        break;
    case A_CLEAR:
        clear_all(s);
        break;
    case A_CE:
        s->error = false;
        set_display(s, "0");
        s->fresh = true;
        break;
    case A_BACK:
        back(s);
        break;
    case A_SIGN:
        negate(s);
        break;
    case A_EQ:
        equals(s);
        break;
    case A_OPEN:
        if (s->nop < STACK - 1) {
            s->op[s->nop++] = A_OPEN;
            set_display(s, "0");
            s->fresh = true;
        }
        break;
    case A_CLOSE:
        close_bracket(s);
        break;
    case A_ADD:
    case A_SUB:
    case A_MUL:
    case A_DIV:
    case A_MOD:
    case A_POW:
    case A_AND:
    case A_OR:
    case A_XOR:
    case A_LSH:
    case A_RSH:
        s->after_op = was_op;
        binary(s, act);
        s->after_op = !s->error;
        break;
    case A_INV:
        s->inv = !s->inv;
        s->after_op = was_op;
        break;
    case A_ANGLE:
        s->angle = (s->angle + 1) % 3;
        app_prefs_set_int("Calculator", "angle", s->angle);
        break;
    case A_HEX:
        set_base(s, 16);
        break;
    case A_DEC:
        set_base(s, 10);
        break;
    case A_OCT:
        set_base(s, 8);
        break;
    case A_BIN:
        set_base(s, 2);
        break;
    default:
        function(s, act);
    }
}

static void show(calc_t *s) {
    ctl_set_text(s->lcd, s->display);
    ctl_set_colors(s->lcd, s->error ? LIGHT_RED : WHITE, BLACK);
    const btn_def_t *L = LAYOUT[s->mode].b;
    static const char *const ANG[3] = {"Deg", "Rad", "Grad"};
    for (int i = 0; i < s->nbtn; i++) {
        const btn_def_t *b = &L[i];
        const char *t = b->label;
        if (s->inv)
            t = b->act == A_SIN   ? "asin"
                : b->act == A_COS ? "acos"
                : b->act == A_TAN ? "atan"
                : b->act == A_SQR ? "sqrt"
                : b->act == A_LN  ? "e^x"
                : b->act == A_LOG ? "10^x"
                : b->act == A_POW ? "y-rt"
                                  : t;
        if (b->act == A_ANGLE)
            t = ANG[s->angle];
        if (strcmp(ctl_text(s->btn[i]), t))
            ctl_set_text(s->btn[i], t);
        if (b->act == A_INV || (b->act >= A_HEX && b->act <= A_BIN)) {
            int base = b->act == A_HEX   ? 16
                       : b->act == A_DEC ? 10
                       : b->act == A_OCT ? 8
                                         : 2;
            bool on = b->act == A_INV ? s->inv : s->base == base;
            ctl_set_colors(s->btn[i], on ? BLACK : WHITE, on ? YELLOW : FN);
        }
        if (prog(s) && b->act < 16)
            ctl_enable(s->btn[i], b->act < s->base);
    }
    if (!s->info)
        return;
    int open = 0;
    for (int i = 0; i < s->nop; i++)
        open += s->op[i] == A_OPEN;
    char b[64];
    if (prog(s))
        snprintf(b, sizeof(b), "%s, 32 bits",
                 s->base == 16  ? "Hex"
                 : s->base == 8 ? "Oct"
                 : s->base == 2 ? "Bin"
                                : "Dec");
    else
        snprintf(b, sizeof(b), "%s%s", ANG[s->angle], s->inv ? "   Inv" : "");
    if (open) {
        int k = (int)strlen(b);
        snprintf(b + k, sizeof(b) - k, "   ( x%d", open);
    }
    ctl_set_text(s->info, b);
}

static void on_btn(control *c, int ev) {
    if (ev != EV_CLICK)
        return;
    calc_t *s = c->user;
    press(s, LAYOUT[s->mode].b[c->id].act);
    show(s);
}

// the window
static void build(calc_t *s) {
    for (int i = 0; i < s->nbtn; i++)
        ctl_destroy(s->btn[i]);
    if (s->lcd)
        ctl_destroy(s->lcd);
    if (s->info)
        ctl_destroy(s->info);
    s->info = NULL;
    int cols = LAYOUT[s->mode].cols, rows = LAYOUT[s->mode].rows;
    int inner = cols * (BTN_W + BTN_PAD) - BTN_PAD;
    int top = 24;
    s->lcd = ctl_label(s->win, BTN_X, 5, inner, 15, "0", LS_RIGHT | CS_BORDER);
    if (s->mode != M_STD) {
        s->info = ctl_label(s->win, BTN_X, 22, inner, 9, "", 0);
        top = 33;
    }
    s->nbtn = LAYOUT[s->mode].n;
    for (int i = 0; i < s->nbtn; i++) {
        const btn_def_t *b = &LAYOUT[s->mode].b[i];
        int w = BTN_W * b->span + BTN_PAD * (b->span - 1);
        control *c = ctl_button(s->win, BTN_X + b->col * (BTN_W + BTN_PAD),
                                top + b->row * (BTN_H + BTN_PAD), w, BTN_H,
                                b->label, i, on_btn);
        ctl_style_add(c, CS_NOFOCUS);
        if (b->bg != NUM)
            ctl_set_colors(c, WHITE, b->bg);
        s->btn[i] = c;
    }
    s->win->w = inner + 2 * BTN_X + 3;
    s->win->h = top + rows * (BTN_H + BTN_PAD) + 20;
    if (s->win->x + s->win->w > g_screen_width)
        s->win->x = g_screen_width > s->win->w ? g_screen_width - s->win->w : 0;
    static const char *const N[MODES] = {"Standard", "Scientific",
                                         "Programmer"};
    for (int m = 0; m < MODES; m++)
        snprintf(s->view[m], sizeof(s->view[m]), "%s %s",
                 m == s->mode ? "*" : " ", N[m]);
    wm_invalidate(s->win);
}

static void set_mode(calc_t *s, int mode) {
    if (mode == s->mode)
        return;
    double v = s->error ? 0 : value(s);
    s->mode = mode;
    s->nval = s->nop = 0;
    s->inv = false;
    s->error = false;
    build(s);
    show_value(s, v);
    show(s);
    app_prefs_set_int("Calculator", "mode", mode);
}

static calc_t *s_me;
static void m_std(void) { set_mode(s_me, M_STD); }
static void m_sci(void) { set_mode(s_me, M_SCI); }
static void m_prog(void) { set_mode(s_me, M_PROG); }

static void m_copy(void) {
    if (!s_me->error)
        clipboard_set_text(s_me->display, s_me->display_len);
}

static void on_close(void) { os_quit_app_by_desc(&calculator_app); }
static void on_about(void) {
    dlg_message(NULL, "About Calculator",
                "Calculator v3.0\nStandard, Scientific, Programmer\n"
                "ASMOS System App\n(c)2026 @drclcomputers");
}

static void calc_init(void *state) {
    calc_t *s = state;
    s_me = s;
    s->win = app_window(s, "Calculator", 40, 30, 105, 124, DARK_GRAY, 0);
    if (!s->win)
        return;
    s->mode = app_prefs_get_int("Calculator", "mode", M_STD);
    if (s->mode < 0 || s->mode >= MODES)
        s->mode = M_STD;
    s->angle = app_prefs_get_int("Calculator", "angle", ANG_DEG);
    if (s->angle < 0 || s->angle > ANG_GRAD)
        s->angle = ANG_DEG;
    s->base = 10;
    build(s);

    menu *f = window_add_menu(s->win, "File");
    menu_add_item(f, "Copy", m_copy);
    menu_add_separator(f);
    menu_add_item(f, "Close", on_close);
    menu_add_separator(f);
    menu_add_item(f, "About Calculator", on_about);
    menu *v = window_add_menu(s->win, "View");
    menu_add_item(v, s->view[M_STD], m_std);
    menu_add_item(v, s->view[M_SCI], m_sci);
    menu_add_item(v, s->view[M_PROG], m_prog);
    clear_all(s);
    show(s);
}

/* the keyboard: digits (A-F in Hex), + - * / . % ( ) ^, Enter (=),
 * Backspace, Esc (clear); Programmer: & | ~ < > */
static void calc_on_frame(void *state) {
    calc_t *s = state;
    if (!s->win || !kb.key_pressed || !window_is_focused(s->win))
        return;
    char c = kb.last_char;
    int act = -1;
    if (c >= '0' && c <= '9')
        act = c - '0';
    else if (prog(s) && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
        act = (c | 0x20) - 'a' + 10;
    else if (kb.last_scancode == ENTER || c == '=')
        act = A_EQ;
    else if (kb.last_scancode == ESC)
        act = A_CLEAR;
    else if (kb.last_scancode == BACKSPACE)
        act = A_BACK;
    else if (c) {
        static const char K[] = "+-*/.%()^&|~<>";
        static const uint8_t ACT[] = {A_ADD, A_SUB,  A_MUL,   A_DIV, A_DOT,
                                      A_PCT, A_OPEN, A_CLOSE, A_POW, A_AND,
                                      A_OR,  A_NOT,  A_LSH,   A_RSH};
        const char *p = strchr(K, c);
        if (p)
            act = ACT[p - K];
    }
    if (act < 0)
        return;
    if (act >= 16 && act != A_EQ && act != A_CLEAR && act != A_BACK) {
        bool has = false;
        for (int i = 0; i < LAYOUT[s->mode].n; i++)
            has |= LAYOUT[s->mode].b[i].act == act;
        if (!has)
            return;
    }
    press(s, act);
    show(s);
}

APP_META("Calculator", calc_t, true, 0, calc_init, calc_on_frame, NULL);
