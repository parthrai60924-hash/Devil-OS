#include <assert.h>
#include <stdint.h>
#include "smp_preempt.h"
static smp_preempt_cpu s;
static uint64_t idle[20],f1[20],f2[20];
static unsigned arg[2];
static void worker(void *p){(void)p;}
static void bootstrap(void){}
int main(void){
    smp_preempt_init(&s,8,16);
    assert(!smp_preempt_exit(&s));
    assert(smp_preempt_spawn(&s,worker,&arg[0],bootstrap)==1);
    assert(smp_preempt_spawn(&s,worker,&arg[1],bootstrap)==2);
    uint64_t *first=s.task[1].frame,*second=s.task[2].frame;
    assert(first[15]==(uint64_t)bootstrap&&first[16]==8&&first[17]==0x202&&first[19]==16);
    assert((first[18]&15)==8);
    assert(smp_preempt_tick(&s,idle)==first&&s.current==1);
    smp_thread_fn fn;void *ctx;
    assert(smp_preempt_entry(&s,&fn,&ctx)&&fn==worker&&ctx==&arg[0]);
    assert(smp_preempt_tick(&s,f1)==second&&s.current==2);
    assert(smp_preempt_exit(&s));
    assert(smp_preempt_tick(&s,f2)==idle&&s.current==0);
    assert(smp_preempt_tick(&s,idle)==f1&&s.current==1);
    assert(smp_preempt_exit(&s));
    assert(smp_preempt_tick(&s,f1)==idle&&s.current==0&&s.switches==5);
    assert(smp_preempt_tick(&s,idle)==idle&&s.current==0);
    assert(smp_preempt_spawn(&s,worker,&arg[0],bootstrap)==1);
    return 0;
}
