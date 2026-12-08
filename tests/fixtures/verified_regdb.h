#ifndef DEVIL_TEST_VERIFIED_REGDB_H
#define DEVIL_TEST_VERIFIED_REGDB_H
/* Test-only synthetic jurisdiction "XZ": not real legal limits and never
 * included in firmware builds (those use the signed generated database). */
static const ar9285_reg_rule reg_XZ[] = {
    {2402000, 2482000, 20000, 40, 0},
};
static const ar9285_reg_country verified_regdb[] = {
    {{'X','Z'}, reg_XZ, 1},
};
#define VERIFIED_REGDB_COUNT (sizeof(verified_regdb)/sizeof(verified_regdb[0]))
#endif
