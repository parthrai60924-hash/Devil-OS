#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include "smp_work.h"
static smp_work_queue q;
static unsigned runs[SMP_WORK_CAPACITY],inputs[SMP_WORK_CAPACITY];
static uint64_t job(void *ctx,unsigned cpu){
    unsigned i=*(unsigned *)ctx;
    __atomic_add_fetch(&runs[i],1,__ATOMIC_RELAXED);
    return (uint64_t)(i+1)*(cpu+1);
}
static void *worker(void *ctx){
    unsigned cpu=*(unsigned *)ctx;
    smp_work_run(&q,cpu,SMP_WORK_CAPACITY);
    return 0;
}
int main(void){
    smp_work_ticket ticket[SMP_WORK_CAPACITY],extra;
    pthread_t threads[4];unsigned cpus[]={0,1,2,3};
    for(unsigned i=0;i<SMP_WORK_CAPACITY;i++){
        inputs[i]=i;
        assert(smp_work_submit(&q,UINT64_C(1)<<(i%4),job,&inputs[i],&ticket[i]));
    }
    assert(!smp_work_submit(&q,1,job,&inputs[0],&extra));
    for(unsigned i=0;i<4;i++)assert(!pthread_create(&threads[i],0,worker,&cpus[i]));
    for(unsigned i=0;i<4;i++)assert(!pthread_join(threads[i],0));
    for(unsigned i=0;i<SMP_WORK_CAPACITY;i++){
        uint64_t value;unsigned cpu;
        assert(smp_work_collect(&q,ticket[i],&value,&cpu)&&cpu==i%4&&value==(uint64_t)(i+1)*(cpu+1));
        assert(runs[i]==1&&!smp_work_collect(&q,ticket[i],&value,&cpu));
    }
    assert(smp_work_submit(&q,1,job,&inputs[0],&extra));
    assert(!smp_work_cancel(&q,ticket[extra.slot]));
    assert(smp_work_cancel(&q,extra)&&!smp_work_run(&q,0,1));
    assert(!smp_work_submit(&q,0,job,&inputs[0],&extra));
    return 0;
}
