#ifndef DEVIL_AMD_NAVI10_DISPLAY_H
#define DEVIL_AMD_NAVI10_DISPLAY_H
#include <stdint.h>
/* Owner supplies verified BAR5 mapping and confirms exclusive ownership
 * of a single independently timed pipe; linked/ODM pipes are unsupported.
 * These callbacks stop timing generators only, not a full DCN modeset. */
typedef struct {
 volatile uint32_t *regs;
 uint64_t bytes;
 unsigned pipe;
 uint32_t saved_otg,saved_vtg;
 int saved;
} amd_navi10_display;
int amd_navi10_display_suspend(void *);
int amd_navi10_display_resume(void *);
/* Only independently timed pipes explicitly owned by the caller.
 * Zero initialize before use. Resume retries retain failed snapshots. */
typedef struct {
 amd_navi10_display pipes[6];
 unsigned mask, pending;
} amd_navi10_display_group;
int amd_navi10_group_suspend(void *);
int amd_navi10_group_resume(void *);
#endif
