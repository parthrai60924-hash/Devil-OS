#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "dv_elf.h"
#include "dv_calc.h"
#include "dv_ted.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ------------------------------ ELF ------------------------------ */
static uint8_t img[0x1100];
static uint8_t dest[0x10000];
static void p16(size_t o, uint16_t v) { img[o] = (uint8_t)v; img[o + 1] = (uint8_t)(v >> 8); }
static void p32(size_t o, uint32_t v) { p16(o, (uint16_t)v); p16(o + 2, (uint16_t)(v >> 16)); }
static void p64(size_t o, uint64_t v) { p32(o, (uint32_t)v); p32(o + 4, (uint32_t)(v >> 32)); }
static void phdr(int i, uint32_t type, uint32_t flags, uint64_t off, uint64_t va,
                 uint64_t fsz, uint64_t msz, uint64_t al)
{
    size_t b = 64 + (size_t)i * 56;
    p32(b, type); p32(b + 4, flags); p64(b + 8, off); p64(b + 16, va);
    p64(b + 24, va); p64(b + 32, fsz); p64(b + 40, msz); p64(b + 48, al);
}
static void build(void)
{
    memset(img, 0, sizeof img);
    img[0] = 0x7f; img[1] = 'E'; img[2] = 'L'; img[3] = 'F';
    img[4] = 2; img[5] = 1; img[6] = 1;
    p16(16, 2); p16(18, 62); p32(20, 1);
    p64(24, 0x401000); p64(32, 64);
    p16(52, 64); p16(54, 56); p16(56, 1);
    phdr(0, 1, 5, 0x1000, 0x401000, 16, 0x2000, 0x1000);
    memset(img + 0x1000, 0xAA, 16);
}
static const dvelf_limits L = { 0x400000ULL, 0x00007FFFFFFFF000ULL, 16ULL << 20, 0 };
static dvelf_status parse(size_t size) { dvelf_info in; return dvelf_parse(img, size, &L, &in); }

static void test_elf(void)
{
    dvelf_info in;
    size_t i;
    build();
    CHECK(dvelf_parse(img, sizeof img, &L, &in) == DVELF_OK);
    CHECK(in.nseg == 1 && in.entry == 0x401000 && in.region_lo == 0x401000 && in.region_size == 0x2000);
    memset(dest, 0xFF, sizeof dest);
    CHECK(dvelf_load_image(&in, img, sizeof img, dest, 0x1000) == DVELF_E_BUFFER);
    CHECK(dvelf_load_image(&in, img, sizeof img, dest, sizeof dest) == DVELF_OK);
    for (i = 0; i < 16; i++) CHECK(dest[i] == 0xAA);
    for (i = 16; i < 0x2000; i++) if (dest[i] != 0) { CHECK(0); break; }
    CHECK(dest[0x2000] == 0xFF);

    CHECK(dvelf_parse(0, 10, &L, &in) == DVELF_E_NULL);
    build(); CHECK(parse(40) == DVELF_E_TOO_SMALL);
    build(); CHECK(parse(100) == DVELF_E_PHRANGE);
    build(); img[0] = 0; CHECK(parse(sizeof img) == DVELF_E_MAGIC);
    build(); img[4] = 1; CHECK(parse(sizeof img) == DVELF_E_CLASS);
    build(); img[5] = 2; CHECK(parse(sizeof img) == DVELF_E_ENDIAN);
    build(); p16(18, 3); CHECK(parse(sizeof img) == DVELF_E_MACHINE);
    build(); p16(16, 3); CHECK(parse(sizeof img) == DVELF_E_TYPE);
    build(); p16(56, 0); CHECK(parse(sizeof img) == DVELF_E_PHRANGE);
    build(); p64(32, 0x10000); CHECK(parse(sizeof img) == DVELF_E_PHRANGE);
    build(); p16(54, 32); CHECK(parse(sizeof img) == DVELF_E_PHENT);
    build(); phdr(0, 1, 5, 0x1000, 0x401000, 0x3000, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_SEG_SIZE);
    build(); phdr(0, 1, 5, 0x1000, 0x401000, 0x200, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_SEG_FILE);
    build(); phdr(0, 1, 5, 0x1000, 0xFFFFFFFF80000000ULL, 16, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_SEG_RANGE);
    build(); phdr(0, 1, 5, 0x1000, 0xFFFFFFFFFFFFF000ULL, 16, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_SEG_RANGE);
    build(); phdr(0, 1, 5, 0x1000, 0x1000, 16, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_SEG_RANGE);
    build(); phdr(0, 1, 7, 0x1000, 0x401000, 16, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_SEG_WX);
    build(); phdr(0, 1, 0x15, 0x1000, 0x401000, 16, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_SEG_FLAGS);
    build(); phdr(0, 1, 5, 0x1000, 0x401000, 16, 0x2000, 0x3000); CHECK(parse(sizeof img) == DVELF_E_SEG_ALIGN);
    build(); phdr(0, 1, 5, 0x1000, 0x401000, 16, 0x2000000ULL, 0x1000); CHECK(parse(sizeof img) == DVELF_E_TOO_BIG);
    build(); p64(24, 0x900000); CHECK(parse(sizeof img) == DVELF_E_ENTRY);
    build(); p64(24, 0x401010); CHECK(parse(sizeof img) == DVELF_E_ENTRY);
    build(); phdr(0, 2, 5, 0x1000, 0x401000, 16, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_DYNAMIC);
    build(); phdr(0, 6, 5, 0x1000, 0x401000, 16, 0x2000, 0x1000); CHECK(parse(sizeof img) == DVELF_E_NO_LOAD);

    build(); p16(56, 2); phdr(1, 1, 6, 0x1000, 0x401800, 16, 16, 1);
    CHECK(parse(sizeof img) == DVELF_E_OVERLAP);
    build(); p16(56, 2); phdr(1, 1, 6, 0x1010, 0x404000, 16, 16, 1);
    memset(img + 0x1010, 0xBB, 16);
    CHECK(dvelf_parse(img, sizeof img, &L, &in) == DVELF_OK);
    CHECK(in.nseg == 2 && in.region_size == 0x4000);
    memset(dest, 0xFF, sizeof dest);
    CHECK(dvelf_load_image(&in, img, sizeof img, dest, sizeof dest) == DVELF_OK);
    CHECK(dest[0x3000] == 0xBB && dest[0x300F] == 0xBB && dest[0x3010] == 0 && dest[0x1000] == 0);
    CHECK(dvelf_strerror(DVELF_E_MAGIC)[0] != 0);
}

/* ------------------------------ Calculator ------------------------------ */
static char out[64];
static const char *run(const char *keys)
{
    dvcalc c;
    dvcalc_init(&c);
    while (*keys) dvcalc_key(&c, (unsigned char)*keys++);
    strcpy(out, dvcalc_display(&c));
    return out;
}
#define CALC(keys, want) do { checks++; if (strcmp(run(keys), want)) { failures++; \
    printf("FAIL calc '%s' => '%s' (want '%s')\n", keys, out, want); } } while (0)

static void test_calc(void)
{
    CALC("1+2=", "3");
    CALC("0.1+0.2=", "0.3");
    CALC("7/2=", "3.5");
    CALC("10/3=", "3.333333");
    CALC("1/0=", "Division by zero");
    CALC("0/0=", "Division by zero");
    CALC("1/0=5", "Division by zero");
    CALC("1/0=c5", "5");
    CALC("2+3*4=", "20");
    CALC("2*3=+4=", "10");
    CALC("5-8=", "-3");
    CALC("-5=", "-5");
    CALC("5+=", "10");
    CALC("999999999*999999999=", "Overflow");
    CALC("123\b\b", "1");
    CALC("1.5\b\b2", "12");
    CALC("12.5*2=", "25");
    CALC("0.5*0.5=", "0.25");
    CALC("0.1*3=", "0.3");
    CALC("1/3*3=", "0.999999");
    CALC("1.2345678", "1.234567");
    CALC("1000000000", "100000000");
    CALC("00", "0");
    CALC("05", "5");
    CALC(".5", "0.5");
    CALC("5n", "-5");
    CALC("5*n3=", "-15");
    CALC("9+0=n", "-9");
    CALC("6x7\n", "42");
    CALC("", "0");
    { dvcalc c; dvcalc_init(&c); CHECK(dvcalc_key(&c, 'q') == 0); CHECK(dvcalc_key(&c, '7') == 1); }
}

/* ------------------------------ Editor ------------------------------ */
static void typestr(dvted *t, const char *s) { while (*s) dvted_insert(t, *s++); }
static int eq(const dvted *t, const char *s)
{
    char o[256];
    size_t n = dvted_copy_out(t, o, sizeof o);
    return n != (size_t)-1 && strcmp(o, s) == 0;
}

static void test_ted(void)
{
    static char st[256];
    dvted t;
    size_t l, c;

    dvted_init(&t, st, sizeof st);
    typestr(&t, "ab\ncd");
    CHECK(dvted_len(&t) == 5 && dvted_pos(&t) == 5 && t.dirty);
    dvted_line_col(&t, &l, &c); CHECK(l == 1 && c == 2);
    CHECK(dvted_line_count(&t) == 2);
    dvted_up(&t);   CHECK(dvted_pos(&t) == 2);
    dvted_line_col(&t, &l, &c); CHECK(l == 0 && c == 2);
    dvted_down(&t); CHECK(dvted_pos(&t) == 5);
    dvted_home(&t); CHECK(dvted_pos(&t) == 3);
    dvted_end(&t);  CHECK(dvted_pos(&t) == 5);
    dvted_left(&t); dvted_left(&t); dvted_left(&t); CHECK(dvted_pos(&t) == 2);
    CHECK(dvted_backspace(&t) == 0); CHECK(eq(&t, "a\ncd")); CHECK(dvted_pos(&t) == 1);
    CHECK(dvted_delete(&t) == 0);    CHECK(eq(&t, "acd"));
    dvted_end(&t); CHECK(dvted_delete(&t) == 0);   /* deletes 'c'? no: end of line 0 is pos 3 */
    CHECK(dvted_delete(&t) == -1);
    dvted_set_pos(&t, 0); CHECK(dvted_backspace(&t) == -1);

    dvted_init(&t, st, sizeof st);
    typestr(&t, "abcdef\nxy\n123456");
    dvted_up(&t);   CHECK(dvted_pos(&t) == 9);
    dvted_up(&t);   CHECK(dvted_pos(&t) == 6);
    dvted_up(&t);   CHECK(dvted_pos(&t) == 0);
    dvted_set_pos(&t, 6);
    dvted_down(&t); CHECK(dvted_pos(&t) == 9);
    dvted_down(&t); CHECK(dvted_pos(&t) == 16);
    dvted_down(&t); CHECK(dvted_pos(&t) == 16);

    dvted_init(&t, st, 8);
    { int i, ok = 0; for (i = 0; i < 7; i++) ok += dvted_insert(&t, 'a') == 0; CHECK(ok == 7); }
    CHECK(dvted_insert(&t, 'b') == -1 && dvted_len(&t) == 7);
    CHECK(dvted_backspace(&t) == 0 && dvted_insert(&t, 'z') == 0);

    dvted_init(&t, st, sizeof st);
    CHECK(dvted_insert(&t, 1) == -2);
    CHECK(dvted_insert(&t, '\t') == 0 && dvted_insert(&t, '\r') == -2);

    dvted_init(&t, st, sizeof st);
    CHECK(dvted_load(&t, "hello\nworld", 11) == 0);
    CHECK(dvted_len(&t) == 11 && dvted_pos(&t) == 0 && !t.dirty && eq(&t, "hello\nworld"));
    dvted_insert(&t, 'X'); CHECK(t.dirty && eq(&t, "Xhello\nworld"));
    dvted_mark_clean(&t); CHECK(!t.dirty);
    CHECK(dvted_load(&t, "a\0b", 3) == -2); CHECK(eq(&t, "Xhello\nworld"));
    CHECK(dvted_line_offset(&t, 0) == 0 && dvted_line_offset(&t, 1) == 7 && dvted_line_offset(&t, 2) == (size_t)-1);
    { dvted s; char tiny[8]; dvted_init(&s, tiny, 8); CHECK(dvted_load(&s, "12345678", 8) == -1); }

    dvted_init(&t, st, sizeof st);
    dvted_load(&t, "0\n1\n2\n3\n4\n5\n6\n7\n8\n9", 19);
    dvted_set_pos(&t, 19);
    CHECK(dvted_scroll_for_cursor(&t, 0, 3) == 7);
    dvted_set_pos(&t, dvted_line_offset(&t, 2));
    CHECK(dvted_scroll_for_cursor(&t, 7, 3) == 2);
    CHECK(dvted_scroll_for_cursor(&t, 0, 3) == 0);
    CHECK(dvted_scroll_for_cursor(&t, 1, 3) == 1);
}

int main(void)
{
    test_elf();
    test_calc();
    test_ted();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
