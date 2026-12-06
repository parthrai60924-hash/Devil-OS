#ifndef DEVIL_ACPI_PCC_H
#define DEVIL_ACPI_PCC_H
#include <stdint.h>
#include <stddef.h>
/* ACPI PCCT types 0-3 initiator polling, type 4 responder service, and
 * type 5 hardware-register commands. SystemMemory registers only. Caller authorizes
 * physical access, owns the channel exclusively, and supplies monotonic time.
 * Never reissue a timed-out command; the firmware may still own the channel. */
typedef struct {
    void *ctx;
    int (*read)(void *,uint64_t,unsigned,uint64_t *);
    int (*write)(void *,uint64_t,unsigned,uint64_t);
    uint64_t (*now_us)(void *);
    void (*relax)(void *);
} acpi_pcc_io;
typedef struct {uint64_t address,mask,preserve,set;unsigned bytes;} acpi_pcc_reg;
typedef struct {
    uint64_t base,length,doorbell,preserve,set,interval_us,timeout_us,last_complete;
    unsigned id,type,bytes,ready,issued,failed,header,gsi,edge,armed;
    acpi_pcc_reg complete,update,error,irq_ack;
    acpi_pcc_io io;
} acpi_pcc;
int acpi_pcc_open(acpi_pcc *,const uint8_t *,size_t,unsigned,const acpi_pcc_io *);
int acpi_pcc_command(acpi_pcc *,unsigned);
/* Type 4: caller owns and routes the firmware interrupt, serializes access,
 * and calls service from a deferred interrupt handler. Return zero if no
 * notification or on failure; never dispatch a type-4 initiator command. */
int acpi_pcc_responder_arm(acpi_pcc *);
int acpi_pcc_responder_service(acpi_pcc *,int (*)(void *,uint32_t,uint64_t,size_t),void *);
/* Type 5: issue the table-defined fixed hardware command. No CPPC opcode. */
int acpi_pcc_hw_command(acpi_pcc *);
/* Test/production caller checks every physical register before use. */
int acpi_pcc_regions_allowed(const acpi_pcc *,int (*)(void *,uint64_t,unsigned),void *);
int acpi_pcc_payload_read(acpi_pcc *,uint64_t,unsigned,uint64_t *);
int acpi_pcc_payload_write(acpi_pcc *,uint64_t,unsigned,uint64_t);
#endif
