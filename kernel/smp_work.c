#include "smp_work.h"
enum {WORK_FREE,WORK_READY,WORK_RUNNING,WORK_DONE};
int smp_work_submit(smp_work_queue *q,uint64_t affinity,smp_work_fn fn,void *ctx,smp_work_ticket *out){
    if(!q||!affinity||!fn||!out)return 0;
    for(unsigned j=0;j<SMP_WORK_CAPACITY;j++){
        unsigned i=(q->cursor+j)%SMP_WORK_CAPACITY;
        smp_work_slot *s=&q->slot[i];
        if(__atomic_load_n(&s->state,__ATOMIC_ACQUIRE)!=WORK_FREE)continue;
        unsigned generation=s->generation+1;if(!generation)generation=1;
        s->generation=generation;__atomic_store_n(&s->affinity,affinity,__ATOMIC_RELAXED);s->fn=fn;s->ctx=ctx;
        out->slot=i;out->generation=generation;q->cursor=(i+1)%SMP_WORK_CAPACITY;
        __atomic_store_n(&s->state,WORK_READY,__ATOMIC_RELEASE);return 1;
    }
    return 0;
}
unsigned smp_work_run(smp_work_queue *q,unsigned cpu,unsigned budget){
    if(!q||cpu>=SMP_WORK_CPUS||!budget)return 0;
    unsigned completed=0;
    for(unsigned i=0;i<SMP_WORK_CAPACITY&&completed<budget;i++){
        smp_work_slot *s=&q->slot[i];
        /* Claim before reading non-atomic payload. A slot can be recycled
         * by the producer immediately after completion/cancellation. */
        if(__atomic_load_n(&s->state,__ATOMIC_ACQUIRE)!=WORK_READY||
           !(__atomic_load_n(&s->affinity,__ATOMIC_RELAXED)&(UINT64_C(1)<<cpu)))continue;
        unsigned expected=WORK_READY;
        if(!__atomic_compare_exchange_n(&s->state,&expected,WORK_RUNNING,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED))continue;
        if(!(__atomic_load_n(&s->affinity,__ATOMIC_RELAXED)&(UINT64_C(1)<<cpu))){
            __atomic_store_n(&s->state,WORK_READY,__ATOMIC_RELEASE);continue;
        }
        s->result=s->fn(s->ctx,cpu);s->worker=cpu;
        __atomic_store_n(&s->state,WORK_DONE,__ATOMIC_RELEASE);completed++;
    }
    return completed;
}
int smp_work_collect(smp_work_queue *q,smp_work_ticket t,uint64_t *result,unsigned *cpu){
    if(!q||!result||!cpu||t.slot>=SMP_WORK_CAPACITY)return 0;
    smp_work_slot *s=&q->slot[t.slot];
    if(__atomic_load_n(&s->state,__ATOMIC_ACQUIRE)!=WORK_DONE||s->generation!=t.generation)return 0;
    *result=s->result;*cpu=s->worker;
    __atomic_store_n(&s->state,WORK_FREE,__ATOMIC_RELEASE);return 1;
}
int smp_work_cancel(smp_work_queue *q,smp_work_ticket t){
    if(!q||t.slot>=SMP_WORK_CAPACITY)return 0;
    smp_work_slot *s=&q->slot[t.slot];
    /* Single BSP producer owns generation. Cancel cannot reclaim running work. */
    if(s->generation!=t.generation)return 0;
    unsigned expected=WORK_READY;
    return __atomic_compare_exchange_n(&s->state,&expected,WORK_FREE,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED);
}
