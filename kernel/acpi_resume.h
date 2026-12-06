#ifndef DEVIL_ACPI_RESUME_H
#define DEVIL_ACPI_RESUME_H
#include <stdint.h>
#include <stddef.h>
/* x86-64 SysV continuation. Caller has to retain its stack and context in RAM.
 * This saves ABI-preserved GPRs only, not machine/device state. */
typedef struct {uint64_t rbx,rbp,r12,r13,r14,r15,rsp,rip;} acpi_cpu_context;
__attribute__((returns_twice)) int acpi_cpu_capture(acpi_cpu_context *);
__attribute__((noreturn)) void acpi_cpu_restore(const acpi_cpu_context *,int);
/* Register devices in dependency order: providers first, consumers last.
 * Suspend occurs in reverse order and resume in forward order. */
enum {ACPI_RESUME_MAX_DEVICES=32};
typedef struct {void *ctx;int (*suspend)(void *);int (*resume)(void *);} acpi_resume_device;
typedef struct {acpi_resume_device device[ACPI_RESUME_MAX_DEVICES];unsigned count;uint32_t asleep;unsigned busy;} acpi_resume_registry;
int acpi_resume_add(acpi_resume_registry *,acpi_resume_device);
int acpi_resume_suspend(acpi_resume_registry *);
int acpi_resume_devices(acpi_resume_registry *);
/* Privileged BSP-only architectural subset. Interrupts must be disabled,
 * and all saved virtual addresses mapped on the active CR3. No SMP, XSAVE,
 * APIC, segment reload or MSR restoration here. */
typedef struct __attribute__((packed)) {uint16_t limit;uint64_t base;} acpi_x86_descriptor;
typedef struct {
    uint64_t cr0,cr3,cr4;
    acpi_x86_descriptor gdtr,idtr;
} acpi_x86_state;
int acpi_x86_capture(acpi_x86_state *);
int acpi_x86_restore_tables(const acpi_x86_state *);
#endif
