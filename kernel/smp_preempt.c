#include "smp_preempt.h"
void smp_preempt_init(smp_preempt_cpu *s,uint16_t cs,uint16_t ss){
    if(!s)return;
    s->current=0;s->cs=cs;s->ss=ss;s->switches=0;
    for(unsigned i=0;i<SMP_PREEMPT_SLOTS;i++){
        s->task[i].frame=0;s->task[i].entry=0;s->task[i].ctx=0;
        s->task[i].ticks=0;s->task[i].state=i?SMP_TASK_FREE:SMP_TASK_RUNNING;
    }
    s->ready=1;
}
int smp_preempt_spawn(smp_preempt_cpu *s,smp_thread_fn fn,void *ctx,void (*bootstrap)(void)){
    if(!s||!s->ready||!fn||!bootstrap)return 0;
    /* This AP is not executing on a retired slot if it is not current. */
    for(unsigned i=1;i<SMP_PREEMPT_SLOTS;i++){
        smp_preempt_task *t=&s->task[i];
        if(i==s->current||(t->state!=SMP_TASK_FREE&&t->state!=SMP_TASK_EXITED))continue;
        uintptr_t top=((uintptr_t)&t->stack[SMP_PREEMPT_STACK]&~(uintptr_t)15)-8;
        uint64_t *frame=(uint64_t *)top-20;
        for(unsigned j=0;j<20;j++)((volatile uint64_t *)frame)[j]=0;
        frame[15]=(uint64_t)bootstrap;frame[16]=s->cs;frame[17]=0x202;
        frame[18]=(uint64_t)top;frame[19]=s->ss;
        t->frame=frame;t->entry=fn;t->ctx=ctx;t->ticks=0;t->state=SMP_TASK_READY;
        return (int)i;
    }
    return 0;
}
uint64_t *smp_preempt_tick(smp_preempt_cpu *s,uint64_t *frame){
    if(!s||!s->ready||!frame||s->current>=SMP_PREEMPT_SLOTS)return frame;
    unsigned old=s->current;smp_preempt_task *t=&s->task[old];
    t->frame=frame;t->ticks++;
    if(t->state==SMP_TASK_RUNNING)t->state=SMP_TASK_READY;
    for(unsigned i=1;i<=SMP_PREEMPT_SLOTS;i++){
        unsigned n=(old+i)%SMP_PREEMPT_SLOTS;
        smp_preempt_task *next=&s->task[n];
        if(next->state!=SMP_TASK_READY||!next->frame)continue;
        next->state=SMP_TASK_RUNNING;s->current=n;
        if(n!=old)s->switches++;
        return next->frame;
    }
    /* Idle context is retained, so this is only reached for invalid state. */
    return frame;
}
int smp_preempt_entry(smp_preempt_cpu *s,smp_thread_fn *fn,void **ctx){
    if(!s||!s->ready||!fn||!ctx||!s->current||s->current>=SMP_PREEMPT_SLOTS||
       s->task[s->current].state!=SMP_TASK_RUNNING)return 0;
    *fn=s->task[s->current].entry;*ctx=s->task[s->current].ctx;return *fn!=0;
}
int smp_preempt_exit(smp_preempt_cpu *s){
    if(!s||!s->ready||!s->current||s->current>=SMP_PREEMPT_SLOTS||
       s->task[s->current].state!=SMP_TASK_RUNNING)return 0;
    s->task[s->current].state=SMP_TASK_EXITED;return 1;
}
