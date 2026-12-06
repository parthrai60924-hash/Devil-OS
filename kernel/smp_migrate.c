#include "smp_migrate.h"
enum {M_FREE,M_READY,M_RUNNING,M_EXITING,M_DONE};
int smp_migrate_attach(smp_migrate_pool *p,unsigned id){
    if(!p||id>=SMP_MIGRATE_CPUS)return 0;
    smp_migrate_cpu *c=&p->cpu[id];
    if(__atomic_load_n(&c->online,__ATOMIC_ACQUIRE))return 0;
    c->current=SMP_MIGRATE_IDLE;c->pending=SMP_MIGRATE_IDLE;c->pending_state=0;
    c->cursor=id;c->idle_frame=0;c->switches=0;
    __atomic_store_n(&c->online,1,__ATOMIC_RELEASE);
    return 1;
}
int smp_migrate_spawn(smp_migrate_pool *p,uint64_t affinity,smp_thread_fn fn,void *ctx,
    void (*bootstrap)(void),uint16_t cs,uint16_t ss,smp_migrate_ticket *out){
    if(!p||!affinity||!fn||!bootstrap||!out||!cs)return 0;
    for(unsigned i=0;i<SMP_MIGRATE_TASKS;i++){
        smp_migrate_task *t=&p->task[i];
        if(__atomic_load_n(&t->state,__ATOMIC_ACQUIRE)!=M_FREE)continue;
        uintptr_t top=((uintptr_t)&t->stack[SMP_PREEMPT_STACK]&~(uintptr_t)15)-8;
        uint64_t *f=(uint64_t *)top-20;
        for(unsigned j=0;j<20;j++)((volatile uint64_t *)f)[j]=0;
        f[15]=(uint64_t)bootstrap;f[16]=cs;f[17]=0x202;f[18]=top;f[19]=ss;
        t->frame=f;t->fn=fn;t->ctx=ctx;t->ticks=0;t->migrations=0;t->last_cpu=SMP_MIGRATE_IDLE;
        __atomic_store_n(&t->affinity,affinity,__ATOMIC_RELAXED);
        if(!++t->generation)++t->generation;
        out->slot=i;out->generation=t->generation;
        __atomic_store_n(&t->state,M_READY,__ATOMIC_RELEASE);return 1;
    }
    return 0;
}
uint64_t *smp_migrate_tick(smp_migrate_pool *p,unsigned id,uint64_t *frame){
    if(!p||id>=SMP_MIGRATE_CPUS||!frame)return frame;
    smp_migrate_cpu *c=&p->cpu[id];
    if(!__atomic_load_n(&c->online,__ATOMIC_ACQUIRE))return frame;
    /* This interrupt is on the NEW stack, so the old context can now be
     * published. Publishing before the assembly switches RSP is unsafe. */
    if(c->pending<SMP_MIGRATE_TASKS){
        __atomic_store_n(&p->task[c->pending].state,c->pending_state,__ATOMIC_RELEASE);
        c->pending=SMP_MIGRATE_IDLE;
    }
    unsigned old=c->current;
    if(old==SMP_MIGRATE_IDLE)c->idle_frame=frame;
    else if(old<SMP_MIGRATE_TASKS){
        smp_migrate_task *t=&p->task[old];t->frame=frame;t->ticks++;
        c->pending=old;
        c->pending_state=__atomic_load_n(&t->state,__ATOMIC_RELAXED)==M_EXITING?M_DONE:M_READY;
        /* Always return to the private idle stack first. This guarantees
         * the suspended thread's stack is no longer executing next tick. */
        c->current=SMP_MIGRATE_IDLE;c->switches++;
        return c->idle_frame;
    }else return frame;
    for(unsigned j=0;j<SMP_MIGRATE_TASKS;j++){
        unsigned i=(c->cursor+j)%SMP_MIGRATE_TASKS;
        smp_migrate_task *t=&p->task[i];
        if(__atomic_load_n(&t->state,__ATOMIC_ACQUIRE)!=M_READY||
           !(__atomic_load_n(&t->affinity,__ATOMIC_RELAXED)&(UINT64_C(1)<<id)))continue;
        unsigned expected=M_READY;
        if(!__atomic_compare_exchange_n(&t->state,&expected,M_RUNNING,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED))continue;
        if(!(__atomic_load_n(&t->affinity,__ATOMIC_RELAXED)&(UINT64_C(1)<<id))){
            __atomic_store_n(&t->state,M_READY,__ATOMIC_RELEASE);continue;
        }
        if(t->last_cpu<SMP_MIGRATE_CPUS&&t->last_cpu!=id)t->migrations++;
        t->last_cpu=id;c->current=i;c->cursor=(i+1)%SMP_MIGRATE_TASKS;c->switches++;
        return t->frame;
    }
    return frame;
}
int smp_migrate_entry(smp_migrate_pool *p,unsigned id,smp_thread_fn *fn,void **ctx){
    if(!p||id>=SMP_MIGRATE_CPUS||!fn||!ctx||p->cpu[id].current>=SMP_MIGRATE_TASKS)return 0;
    smp_migrate_task *t=&p->task[p->cpu[id].current];
    if(__atomic_load_n(&t->state,__ATOMIC_RELAXED)!=M_RUNNING)return 0;
    *fn=t->fn;*ctx=t->ctx;return *fn!=0;
}
int smp_migrate_exit(smp_migrate_pool *p,unsigned id){
    if(!p||id>=SMP_MIGRATE_CPUS||p->cpu[id].current>=SMP_MIGRATE_TASKS)return 0;
    smp_migrate_task *t=&p->task[p->cpu[id].current];
    if(__atomic_load_n(&t->state,__ATOMIC_RELAXED)!=M_RUNNING)return 0;
    __atomic_store_n(&t->state,M_EXITING,__ATOMIC_RELAXED);return 1;
}
int smp_migrate_set_affinity(smp_migrate_pool *p,smp_migrate_ticket ticket,uint64_t affinity){
    if(!p||!affinity||ticket.slot>=SMP_MIGRATE_TASKS)return 0;
    smp_migrate_task *t=&p->task[ticket.slot];
    unsigned state=__atomic_load_n(&t->state,__ATOMIC_ACQUIRE);
    if(t->generation!=ticket.generation||(state!=M_READY&&state!=M_RUNNING))return 0;
    __atomic_store_n(&t->affinity,affinity,__ATOMIC_RELEASE);return 1;
}
int smp_migrate_collect(smp_migrate_pool *p,smp_migrate_ticket ticket,unsigned *moves,uint64_t *ticks){
    if(!p||!moves||!ticks||ticket.slot>=SMP_MIGRATE_TASKS)return 0;
    smp_migrate_task *t=&p->task[ticket.slot];
    if(__atomic_load_n(&t->state,__ATOMIC_ACQUIRE)!=M_DONE||t->generation!=ticket.generation)return 0;
    *moves=t->migrations;*ticks=t->ticks;
    __atomic_store_n(&t->state,M_FREE,__ATOMIC_RELEASE);return 1;
}
