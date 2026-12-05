#include "dv_ted.h"

static size_t gap_size(const dvted *t) { return t->gap_end - t->gap_start; }
size_t dvted_len(const dvted *t) { return t->cap - gap_size(t); }
size_t dvted_pos(const dvted *t) { return t->gap_start; }

char dvted_at(const dvted *t, size_t i)
{
    if (i >= dvted_len(t)) return 0;
    return i < t->gap_start ? t->buf[i] : t->buf[i + gap_size(t)];
}

static void move_gap(dvted *t, size_t pos)
{
    size_t n = dvted_len(t);
    if (pos > n) pos = n;
    while (t->gap_start > pos) { t->buf[--t->gap_end] = t->buf[--t->gap_start]; }
    while (t->gap_start < pos) { t->buf[t->gap_start++] = t->buf[t->gap_end++]; }
}

static size_t line_start(const dvted *t, size_t p)
{
    while (p > 0 && dvted_at(t, p - 1) != '\n') p--;
    return p;
}
static size_t line_end(const dvted *t, size_t p)
{
    size_t n = dvted_len(t);
    while (p < n && dvted_at(t, p) != '\n') p++;
    return p;
}
static void set_want(dvted *t) { t->want_col = t->gap_start - line_start(t, t->gap_start); }

void dvted_init(dvted *t, char *storage, size_t cap)
{
    if (!storage || cap < 2) { t->buf = 0; t->cap = 0; }
    else { t->buf = storage; t->cap = cap; }
    t->gap_start = 0; t->gap_end = t->cap; t->want_col = 0; t->dirty = 0;
}

void dvted_set_pos(dvted *t, size_t pos) { move_gap(t, pos); set_want(t); }

int dvted_insert(dvted *t, char ch)
{
    unsigned char u = (unsigned char)ch;
    if (!(ch == '\n' || ch == '\t' || (u >= 32 && u != 127))) return -2;
    if (dvted_len(t) + 1 >= t->cap) return -1;
    t->buf[t->gap_start++] = ch;
    t->dirty = 1;
    set_want(t);
    return 0;
}

int dvted_backspace(dvted *t)
{
    if (t->gap_start == 0) return -1;
    t->gap_start--;
    t->dirty = 1;
    set_want(t);
    return 0;
}

int dvted_delete(dvted *t)
{
    if (t->gap_end >= t->cap) return -1;
    t->gap_end++;
    t->dirty = 1;
    set_want(t);
    return 0;
}

void dvted_left(dvted *t)  { if (t->gap_start > 0) move_gap(t, t->gap_start - 1); set_want(t); }
void dvted_right(dvted *t) { if (t->gap_start < dvted_len(t)) move_gap(t, t->gap_start + 1); set_want(t); }
void dvted_home(dvted *t)  { move_gap(t, line_start(t, t->gap_start)); set_want(t); }
void dvted_end(dvted *t)   { move_gap(t, line_end(t, t->gap_start)); set_want(t); }

void dvted_up(dvted *t)
{
    size_t pos = t->gap_start, ls = line_start(t, pos), pe, ps, len, col;
    if (ls == 0) { move_gap(t, 0); return; }
    pe = ls - 1;
    ps = line_start(t, pe);
    len = pe - ps;
    col = t->want_col < len ? t->want_col : len;
    move_gap(t, ps + col);
}

void dvted_down(dvted *t)
{
    size_t n = dvted_len(t), le = line_end(t, t->gap_start), ns, ne, len, col;
    if (le >= n) { move_gap(t, n); return; }
    ns = le + 1;
    ne = line_end(t, ns);
    len = ne - ns;
    col = t->want_col < len ? t->want_col : len;
    move_gap(t, ns + col);
}

int dvted_load(dvted *t, const char *data, size_t len)
{
    size_t i;
    if (len > 0 && !data) return -2;
    if (len + 1 > t->cap) return -1;
    for (i = 0; i < len; i++) if (data[i] == 0) return -2;
    t->gap_start = 0;
    t->gap_end = t->cap - len;
    for (i = 0; i < len; i++) t->buf[t->gap_end + i] = data[i];
    t->dirty = 0;
    t->want_col = 0;
    return 0;
}

size_t dvted_copy_out(const dvted *t, char *dst, size_t dstcap)
{
    size_t n = dvted_len(t), i, k = 0;
    if (!dst || dstcap < n + 1) return (size_t)-1;
    for (i = 0; i < t->gap_start; i++) dst[k++] = t->buf[i];
    for (i = t->gap_end; i < t->cap; i++) dst[k++] = t->buf[i];
    dst[k] = 0;
    return n;
}

void dvted_mark_clean(dvted *t) { t->dirty = 0; }

void dvted_line_col(const dvted *t, size_t *line, size_t *col)
{
    size_t i, l = 0, pos = t->gap_start;
    for (i = 0; i < pos; i++) if (dvted_at(t, i) == '\n') l++;
    if (line) *line = l;
    if (col) *col = pos - line_start(t, pos);
}

size_t dvted_line_count(const dvted *t)
{
    size_t i, n = dvted_len(t), l = 1;
    for (i = 0; i < n; i++) if (dvted_at(t, i) == '\n') l++;
    return l;
}

size_t dvted_line_offset(const dvted *t, size_t line)
{
    size_t p = 0, l = 0, n = dvted_len(t), e;
    while (l < line) {
        e = line_end(t, p);
        if (e >= n) return (size_t)-1;
        p = e + 1;
        l++;
    }
    return p;
}

size_t dvted_scroll_for_cursor(const dvted *t, size_t top, size_t rows)
{
    size_t line;
    if (rows == 0) return top;
    dvted_line_col(t, &line, 0);
    if (line < top) return line;
    if (line >= top + rows) return line - rows + 1;
    return top;
}
