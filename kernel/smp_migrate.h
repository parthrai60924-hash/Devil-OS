#ifndef DEVIL_SMP_MIGRATE_H
#define DEVIL_SMP_MIGRATE_H
#include <stdint.h>
#include "smp_preempt.h"
/* Shared preemptive kernel threads. The BSP is the sole producer/collector.
 * Each AP owns its CPU record. Thread callbacks must tolerate migration and
 * cannot use core-local state, unprotected drivers, or floating point.
 * All local scheduler calls execute with interrupts disabled. */
enum {SMP_MIGRATE_TASKS=64,SMP_MIGRATE_CPUS=64,SMP_MIGRATE_IDLE=64};
typedef struct {
    unsigned state, generation, last_cpu, migrations;
    uint64_t affinity,ticks;
    uint64_t *frame;
    smp_thread_fn fn;
    void *ctx;
    uint8_t stack[SMP_PREEMPT_STACK] __attribute__((aligned(16)));
} smp_migrate_task;
typedef struct {
    unsigned current,pending,pending_state,cursor,online;
    uint64_t *idle_frame;
    uint64_t switches;
} smp_migrate_cpu;
typedef struct {
    smp_migrate_task task[SMP_MIGRATE_TASKS];
    smp_migrate_cpu cpu[SMP_MIGRATE_CPUS];
} smp_migrate_pool;
typedef struct {unsigned slot,generation;} smp_migrate_ticket;
int smp_migrate_attach(smp_migrate_pool *,unsigned);
int smp_migrate_spawn(smp_migrate_pool *,uint64_t,smp_thread_fn,void *,void (*)(void),uint16_t,uint16_t,smp_migrate_ticket *);
uint64_t *smp_migrate_tick(smp_migrate_pool *,unsigned,uint64_t *);
int smp_migrate_entry(smp_migrate_pool *,unsigned,smp_thread_fn *,void **);
int smp_migrate_exit(smp_migrate_pool *,unsigned);
int smp_migrate_set_affinity(smp_migrate_pool *,smp_migrate_ticket,uint64_t);
int smp_migrate_collect(smp_migrate_pool *,smp_migrate_ticket,unsigned *,uint64_t *);
#endif
