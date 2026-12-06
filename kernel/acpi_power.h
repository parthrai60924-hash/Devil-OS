#ifndef DEVIL_ACPI_POWER_H
#define DEVIL_ACPI_POWER_H
#include <stdint.h>
#include <stddef.h>
#include "acpi_sleep.h"
#include "acpi_cppc.h"
#include "acpi_s3_transaction.h"
/* FADT and DSDT must already be mapped and checksum-validated. */
void acpi_power_configure(const uint8_t *,size_t,const uint8_t *,size_t);
typedef struct {const uint8_t *body;size_t length;} acpi_aml_block;
enum {ACPI_MAX_SSDTS=64};
/* SSDT bodies are checksum-validated and supplied in root table order. */
void acpi_power_configure_tables(const uint8_t *,size_t,const uint8_t *,size_t,
                                 const acpi_aml_block *,size_t);
int acpi_power_s5_available(void);
int acpi_power_reset_available(void);
int acpi_power_shutdown(void);
int acpi_power_reset(void);
/* Limited static Name(_S5_, Package(...)) recognizer; not an AML interpreter. */
int acpi_static_s5(const uint8_t *,size_t,unsigned *,unsigned *);
int acpi_power_aml_available(void);
/* Caller authorizes byte-level AML region access and retains this policy object. */
void acpi_power_bind_aml_io(const aml_region_io *);
int acpi_power_sleep_type(unsigned,unsigned *,unsigned *);
int acpi_power_s1_available(void);
/* Fixed-register BSP backend. The platform owns the retained low page,
 * wake sources, CPU/APIC restore entry and device registry. */
int acpi_power_s3_prepare(acpi_s3_transaction *,acpi_resume_registry *,
                          void *,size_t,uint32_t,uint32_t,uint64_t,uint64_t);
int acpi_power_s3_request(acpi_s3_transaction *);
/* Requires platform-supplied quiescence, wake setup and restoration. */
int acpi_power_s1_enter(void);
int acpi_power_sleep(unsigned,const acpi_sleep_ops *);
/* BSP-only opt-in path. Exact ACPI Processor ID, firmware-enabled direct NVS registers. */
int acpi_power_cppc_open(unsigned processor_id,acpi_cppc *);
/* PCCT must remain mapped and checksum validated. Only one BSP-owned
 * generic PCC subspace is supported. */
void acpi_power_set_pcct(const uint8_t *,size_t);
/* Optional BSP-serialized platform policy transaction. A failed prepare
 * must leave the system usable. Restore failures retain state for retry. */
typedef struct {void *ctx;int (*save)(void *);int (*restore)(void *);} acpi_cpu_policy_ops;
int acpi_power_bind_cpu_policy(const acpi_cpu_policy_ops *);
int acpi_power_retry_cpu_policy(void);
#endif
