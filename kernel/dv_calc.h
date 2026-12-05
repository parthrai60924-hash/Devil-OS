/*
 * dv_calc: calculator engine for DEVIL OS. No floating point.
 *
 * Numbers are fixed-point decimals: int64 scaled by 10^6, so up to 9 integer
 * digits and 6 decimal digits. Results beyond +/-999999999.999999 give
 * "Overflow". Division truncates toward zero at 6 decimals (1/3*3 = 0.999999).
 * Operators are evaluated left to right (2+3*4 = 20), like a basic calculator.
 *
 * Keys for dvcalc_key(): 0-9  . ,  + - * / (x also multiplies)  = Enter
 *                        Backspace/Delete  c C Esc (clear)  n N (negate)
 */
#ifndef DV_CALC_H
#define DV_CALC_H
#include <stdint.h>

#define DVCALC_SCALE 1000000LL
#define DVCALC_LIMIT 999999999999999LL

typedef enum { DVCALC_OK = 0, DVCALC_ERR_DIV0, DVCALC_ERR_OVERFLOW } dvcalc_err;

typedef struct {
    int64_t acc;
    char op;                /* pending operator or 0 */
    char entry[24];
    int len, has_dot, neg, entering, int_digits, frac_digits;
    dvcalc_err err;
    char disp[40];
} dvcalc;

void dvcalc_init(dvcalc *c);
void dvcalc_clear(dvcalc *c);
void dvcalc_digit(dvcalc *c, int d);
void dvcalc_dot(dvcalc *c);
void dvcalc_op(dvcalc *c, char op);
void dvcalc_equals(dvcalc *c);
void dvcalc_backspace(dvcalc *c);
void dvcalc_negate(dvcalc *c);
int  dvcalc_key(dvcalc *c, int ch);          /* 1 if the key was a calculator key */
const char *dvcalc_display(dvcalc *c);
char dvcalc_pending_op(const dvcalc *c);
#endif
