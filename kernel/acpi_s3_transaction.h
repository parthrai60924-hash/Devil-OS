#ifndef DEVIL_ACPI_S3_TRANSACTION_H
#define DEVIL_ACPI_S3_TRANSACTION_H
#include "acpi_s3.h"
#include "acpi_resume.h"
/* Single BSP, serialized, initially zeroed state. Platform must reserve
 * and map the trampoline, FACS and retained context independently, configure
 * wake sources, and restore machine state BEFORE finishing after a real wake.
 * No actual sleep entry or automatic boot invocation is provided here. */
typedef struct {
    acpi_resume_registry *devices;
    volatile uint8_t *facs;
    size_t facs_size;
    acpi_facs_saved saved;
    unsigned prepared, busy;
} acpi_s3_transaction;
int acpi_s3_prepare(acpi_s3_transaction *,acpi_resume_registry *,
    volatile uint8_t *,size_t,void *,size_t,uint32_t,uint32_t,uint64_t,uint64_t);
/* Also usable to abort before sleep. Failed cleanup preserves state for retry. */
int acpi_s3_finish(acpi_s3_transaction *);
#endif
