#ifndef DEVIL_SMP_PREEMPT_H
#define DEVIL_SMP_PREEMPT_H
#include <stdint.h>
/* Per-AP preemptive kernel scheduler. Each AP exclusively owns its queue and
 * stacks; local interrupts must be disabled for mutation. No migration or
 * untrusted code. Slot zero is the retained AP service/idle context. */
enum {SMP_PREEMPT_SLOTS=4,SMP_PREEMPT_STACK=8192};
enum {SMP_TASK_FREE,SMP_TASK_READY,SMP_TASK_RUNNING,SMP_TASK_EXITED};
typedef void (*smp_thread_fn)(void *);
typedef struct {
    uint64_t *frame;
    smp_thread_fn entry;
    void *ctx;
    unsigned state;
    uint64_t ticks;
    uint8_t stack[SMP_PREEMPT_STACK] __attribute__((aligned(16)));
} smp_preempt_task;
typedef struct {
    smp_preempt_task task[SMP_PREEMPT_SLOTS];
    unsigned current,ready;
    uint16_t cs,ss;
    uint64_t switches;
} smp_preempt_cpu;
void smp_preempt_init(smp_preempt_cpu *,uint16_t,uint16_t);
int smp_preempt_spawn(smp_preempt_cpu *,smp_thread_fn,void *,void (*)(void));
uint64_t *smp_preempt_tick(smp_preempt_cpu *,uint64_t *);
int smp_preempt_entry(smp_preempt_cpu *,smp_thread_fn *,void **);
int smp_preempt_exit(smp_preempt_cpu *);
#endif
