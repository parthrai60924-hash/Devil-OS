#ifndef DEVIL_ACPI_PCC_H
#define DEVIL_ACPI_PCC_H
#include <stdint.h>
#include <stddef.h>
/* ACPI PCCT types 0-2, polling (no completion IRQ requested), SystemMemory doorbell only. Caller authorizes
 * physical access, owns the channel exclusively, and supplies monotonic time.
 * Never reissue a timed-out command; the firmware may still own the channel. */
typedef struct {
    void *ctx;
    int (*read)(void *,uint64_t,unsigned,uint64_t *);
    int (*write)(void *,uint64_t,unsigned,uint64_t);
    uint64_t (*now_us)(void *);
    void (*relax)(void *);
} acpi_pcc_io;
typedef struct {
    uint64_t base,length,doorbell,preserve,set,interval_us,timeout_us,last_complete;
    unsigned id,type,bytes,ready,issued,failed;
    acpi_pcc_io io;
} acpi_pcc;
int acpi_pcc_open(acpi_pcc *,const uint8_t *,size_t,unsigned,const acpi_pcc_io *);
int acpi_pcc_command(acpi_pcc *,unsigned);
int acpi_pcc_payload_read(acpi_pcc *,uint64_t,unsigned,uint64_t *);
int acpi_pcc_payload_write(acpi_pcc *,uint64_t,unsigned,uint64_t);
#endif
