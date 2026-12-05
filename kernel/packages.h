#ifndef DEVIL_PACKAGES_H
#define DEVIL_PACKAGES_H

#include <stdint.h>

int packages_execute(const char *command);


/* Alpha 3.4 - Application Manager API */

typedef struct {
    const char *name;
    const char *version;
    const char *description;
    int installed;
} packages_app_info_t;

uint32_t packages_app_count(void);
int packages_app_get(uint32_t index, packages_app_info_t *out);
int packages_app_install_index(uint32_t index);
int packages_app_remove_index(uint32_t index);


typedef struct {
    const char *name;
    const char *status;
    const char *detail;
} packages_browser_info_t;

unsigned packages_browser_count(void);
const packages_browser_info_t *packages_browser_get(unsigned index);
int packages_app_is_browser(const char *name);

#endif
