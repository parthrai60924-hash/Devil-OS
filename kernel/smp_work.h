#ifndef DEVIL_SMP_WORK_H
#define DEVIL_SMP_WORK_H
#include <stdint.h>
/* BSP-owned submission/collection, multiple AP consumers. Tasks must be
 * bounded, nonblocking, AP-safe kernel callbacks; no GUI/driver access.
 * This queue does not migrate or preempt the legacy BSP scheduler tasks. */
enum {SMP_WORK_CAPACITY=128,SMP_WORK_CPUS=64};
typedef uint64_t (*smp_work_fn)(void *,unsigned);
typedef struct {unsigned slot,generation;} smp_work_ticket;
typedef struct {
    unsigned state,generation,worker;
    uint64_t affinity,result;
    smp_work_fn fn;
    void *ctx;
} smp_work_slot;
typedef struct {smp_work_slot slot[SMP_WORK_CAPACITY];unsigned cursor;} smp_work_queue;
/* Queue starts zero-initialized; only the BSP submits/collects/cancels. */
int smp_work_submit(smp_work_queue *,uint64_t,smp_work_fn,void *,smp_work_ticket *);
unsigned smp_work_run(smp_work_queue *,unsigned,unsigned);
int smp_work_collect(smp_work_queue *,smp_work_ticket,uint64_t *,unsigned *);
int smp_work_cancel(smp_work_queue *,smp_work_ticket);
#endif
