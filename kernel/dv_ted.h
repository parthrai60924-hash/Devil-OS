/*
 * dv_ted: gap-buffer text-editor core for DEVIL OS.
 * The caller supplies the storage. Capacity is cap-1 bytes of text.
 * No allocation, no libc. File I/O and drawing stay in the GUI/VFS layer:
 * use dvted_load() after reading a file and dvted_copy_out() before writing it.
 */
#ifndef DV_TED_H
#define DV_TED_H
#include <stddef.h>

typedef struct {
    char *buf;
    size_t cap, gap_start, gap_end, want_col;
    int dirty;
} dvted;

void   dvted_init(dvted *t, char *storage, size_t cap);
size_t dvted_len(const dvted *t);
size_t dvted_pos(const dvted *t);
void   dvted_set_pos(dvted *t, size_t pos);
char   dvted_at(const dvted *t, size_t i);              /* 0 if out of range */

int dvted_insert(dvted *t, char ch);    /* 0 ok, -1 full, -2 rejected char */
int dvted_backspace(dvted *t);          /* 0 ok, -1 nothing to delete */
int dvted_delete(dvted *t);             /* 0 ok, -1 nothing to delete */

void dvted_left(dvted *t);
void dvted_right(dvted *t);
void dvted_up(dvted *t);
void dvted_down(dvted *t);
void dvted_home(dvted *t);
void dvted_end(dvted *t);

int    dvted_load(dvted *t, const char *data, size_t len);   /* 0, -1 too big, -2 has NUL */
size_t dvted_copy_out(const dvted *t, char *dst, size_t dstcap); /* length, or (size_t)-1 */
void   dvted_mark_clean(dvted *t);

void   dvted_line_col(const dvted *t, size_t *line, size_t *col);
size_t dvted_line_count(const dvted *t);
size_t dvted_line_offset(const dvted *t, size_t line);   /* (size_t)-1 if no such line */
size_t dvted_scroll_for_cursor(const dvted *t, size_t top, size_t rows);
#endif
