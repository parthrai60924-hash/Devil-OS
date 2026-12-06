#ifndef DEVIL_ACPI_S3_TRANSACTION_H
#define DEVIL_ACPI_S3_TRANSACTION_H
#include "acpi_s3.h"
#include "acpi_resume.h"
#include "acpi_ap_restart.h"
/* Single BSP, serialized, initially zeroed state. Platform must reserve
 * and map the trampoline, FACS and retained context independently, configure
 * wake sources, and restore machine state BEFORE finishing after a real wake.
 * No actual sleep entry or automatic boot invocation is provided here. */
typedef struct {
    acpi_resume_registry *devices;
    volatile uint8_t *facs;
    size_t facs_size;
    acpi_facs_saved saved;
    unsigned prepared, busy, woke;
    acpi_ap_restart_state *aps;
    const acpi_ap_restart_target *targets;
    const acpi_ap_restart_ops *restart_ops;
    uint64_t restart_timeout;
} acpi_s3_transaction;
int acpi_s3_prepare(acpi_s3_transaction *,acpi_resume_registry *,
    volatile uint8_t *,size_t,void *,size_t,uint32_t,uint32_t,uint64_t,uint64_t);
/* Attach prepared and retained AP restart resources before entering S3. */
int acpi_s3_bind_aps(acpi_s3_transaction *,acpi_ap_restart_state *,const acpi_ap_restart_target *,const acpi_ap_restart_ops *,uint64_t);
/* Real wake path: BSP platform architecture must already be restored. APs
 * restart before any dependent device resumes. Never use the abort path on wake. */
int acpi_s3_finish_after_wake(acpi_s3_transaction *);
/* Abort before sleep, or finish a uniprocessor wake. Failed cleanup retains state. */
int acpi_s3_finish(acpi_s3_transaction *);
#endif
