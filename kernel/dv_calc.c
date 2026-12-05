#include "dv_calc.h"

typedef unsigned __int128 u128;

/* Bitwise 128/64 long division. Avoids __udivti3 so the kernel needs no compiler-rt. */
static u128 udiv128(u128 n, uint64_t d)
{
    u128 q = 0, r = 0;
    int i;
    for (i = 127; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1);
        if (r >= d) { r -= d; q |= ((u128)1 << i); }
    }
    return q;
}

static void reset_entry(dvcalc *c)
{
    c->len = 0; c->entry[0] = 0; c->has_dot = 0; c->neg = 0;
    c->int_digits = 0; c->frac_digits = 0;
}
static void begin_entry(dvcalc *c) { reset_entry(c); c->entering = 1; }

void dvcalc_clear(dvcalc *c)
{
    c->acc = 0; c->op = 0; c->entering = 0; c->err = DVCALC_OK;
    reset_entry(c);
    c->disp[0] = 0;
}
void dvcalc_init(dvcalc *c) { dvcalc_clear(c); }

static int64_t parse_entry(const dvcalc *c)
{
    int64_t ip = 0, fp = 0, v;
    int fd = 0, dot = 0, i;
    for (i = 0; i < c->len; i++) {
        char ch = c->entry[i];
        if (ch == '.') { dot = 1; continue; }
        if (!dot) ip = ip * 10 + (ch - '0');
        else if (fd < 6) { fp = fp * 10 + (ch - '0'); fd++; }
    }
    while (fd < 6) { fp *= 10; fd++; }
    v = ip * DVCALC_SCALE + fp;
    return c->neg ? -v : v;
}

static dvcalc_err apply(int64_t a, char op, int64_t b, int64_t *res)
{
    int64_t r;
    if (op == '+') r = a + b;
    else if (op == '-') r = a - b;
    else {
        uint64_t ua = a < 0 ? (uint64_t)(-a) : (uint64_t)a;
        uint64_t ub = b < 0 ? (uint64_t)(-b) : (uint64_t)b;
        int neg = (a < 0) != (b < 0);
        u128 q;
        if (op == '*') q = udiv128((u128)ua * ub, (uint64_t)DVCALC_SCALE);
        else {
            if (b == 0) return DVCALC_ERR_DIV0;
            q = udiv128((u128)ua * (uint64_t)DVCALC_SCALE, ub);
        }
        if (q > (u128)DVCALC_LIMIT) return DVCALC_ERR_OVERFLOW;
        r = (int64_t)q;
        if (neg) r = -r;
    }
    if (r > DVCALC_LIMIT || r < -DVCALC_LIMIT) return DVCALC_ERR_OVERFLOW;
    *res = r;
    return DVCALC_OK;
}

static int do_apply(dvcalc *c, int64_t v)
{
    int64_t r = 0;
    dvcalc_err e = apply(c->acc, c->op, v, &r);
    if (e != DVCALC_OK) { c->err = e; c->entering = 0; c->op = 0; return 0; }
    c->acc = r;
    return 1;
}

void dvcalc_digit(dvcalc *c, int d)
{
    if (c->err || d < 0 || d > 9) return;
    if (!c->entering) begin_entry(c);
    if (!c->has_dot) {
        if (c->len == 1 && c->entry[0] == '0') {
            if (d == 0) return;
            c->entry[0] = (char)('0' + d);
            return;
        }
        if (c->int_digits >= 9) return;
        c->int_digits++;
    } else {
        if (c->frac_digits >= 6) return;
        c->frac_digits++;
    }
    c->entry[c->len++] = (char)('0' + d);
    c->entry[c->len] = 0;
}

void dvcalc_dot(dvcalc *c)
{
    if (c->err) return;
    if (!c->entering) begin_entry(c);
    if (c->has_dot) return;
    if (c->len == 0) { c->entry[c->len++] = '0'; c->int_digits = 1; }
    c->entry[c->len++] = '.';
    c->entry[c->len] = 0;
    c->has_dot = 1;
}

void dvcalc_op(dvcalc *c, char op)
{
    if (c->err) return;
    if (op != '+' && op != '-' && op != '*' && op != '/') return;
    if (c->entering) {
        int64_t v = parse_entry(c);
        if (c->op) { if (!do_apply(c, v)) return; }
        else c->acc = v;
        c->entering = 0;
        reset_entry(c);
    }
    c->op = op;
}

void dvcalc_equals(dvcalc *c)
{
    if (c->err) return;
    if (c->entering) {
        int64_t v = parse_entry(c);
        if (c->op) { if (!do_apply(c, v)) return; }
        else c->acc = v;
        c->entering = 0;
        reset_entry(c);
    } else if (c->op) {
        if (!do_apply(c, c->acc)) return;
    }
    c->op = 0;
}

void dvcalc_backspace(dvcalc *c)
{
    char ch;
    if (c->err || !c->entering || c->len == 0) return;
    ch = c->entry[--c->len];
    c->entry[c->len] = 0;
    if (ch == '.') c->has_dot = 0;
    else if (c->has_dot) c->frac_digits--;
    else c->int_digits--;
}

void dvcalc_negate(dvcalc *c)
{
    if (c->err) return;
    if (c->entering) c->neg = !c->neg;
    else if (c->op) { begin_entry(c); c->neg = 1; }   /* 5 * -3 */
    else c->acc = -c->acc;
}

static void set_str(char *dst, const char *s)
{
    int i = 0;
    while (s[i]) { dst[i] = s[i]; i++; }
    dst[i] = 0;
}

static void format_value(int64_t v, char *out)
{
    char tmp[24], f[6];
    int n = 0, p = 0, i, last;
    uint64_t u = v < 0 ? (uint64_t)(-v) : (uint64_t)v;
    uint64_t ip = u / (uint64_t)DVCALC_SCALE, fp = u % (uint64_t)DVCALC_SCALE;
    if (v < 0) out[p++] = '-';
    if (ip == 0) tmp[n++] = '0';
    else while (ip) { tmp[n++] = (char)('0' + ip % 10); ip /= 10; }
    while (n) out[p++] = tmp[--n];
    if (fp) {
        for (i = 5; i >= 0; i--) { f[i] = (char)('0' + fp % 10); fp /= 10; }
        last = 5;
        while (last >= 0 && f[last] == '0') last--;
        out[p++] = '.';
        for (i = 0; i <= last; i++) out[p++] = f[i];
    }
    out[p] = 0;
}

const char *dvcalc_display(dvcalc *c)
{
    if (c->err == DVCALC_ERR_DIV0) set_str(c->disp, "Division by zero");
    else if (c->err == DVCALC_ERR_OVERFLOW) set_str(c->disp, "Overflow");
    else if (c->entering) {
        int p = 0, i;
        if (c->neg) c->disp[p++] = '-';
        if (c->len == 0) c->disp[p++] = '0';
        else for (i = 0; i < c->len; i++) c->disp[p++] = c->entry[i];
        c->disp[p] = 0;
    } else format_value(c->acc, c->disp);
    return c->disp;
}

char dvcalc_pending_op(const dvcalc *c) { return c->op; }

int dvcalc_key(dvcalc *c, int ch)
{
    if (ch >= '0' && ch <= '9') { dvcalc_digit(c, ch - '0'); return 1; }
    switch (ch) {
    case '.': case ',': dvcalc_dot(c); return 1;
    case '+': case '-': case '/': dvcalc_op(c, (char)ch); return 1;
    case '*': case 'x': case 'X': dvcalc_op(c, '*'); return 1;
    case '=': case '\n': case '\r': dvcalc_equals(c); return 1;
    case '\b': case 127: dvcalc_backspace(c); return 1;
    case 'c': case 'C': case 27: dvcalc_clear(c); return 1;
    case 'n': case 'N': dvcalc_negate(c); return 1;
    default: return 0;
    }
}
