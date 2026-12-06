#include <assert.h>
#include <stdint.h>
#include "smp_migrate.h"
static smp_migrate_pool p;
static uint64_t idle0[20],idle1[20],saved0[20],saved1[20];
static void entry(void *ctx){(void)ctx;}
static void bootstrap(void){}
int main(void){
    assert(smp_migrate_attach(&p,0)&&smp_migrate_attach(&p,1));
    assert(!smp_migrate_attach(&p,0));
    smp_migrate_ticket t;
    assert(smp_migrate_spawn(&p,1,entry,0,bootstrap,8,16,&t));
    assert(smp_migrate_tick(&p,1,idle1)==idle1);
    assert(smp_migrate_tick(&p,0,idle0)==p.task[t.slot].frame);
    assert(smp_migrate_set_affinity(&p,t,2));
    assert(smp_migrate_tick(&p,1,idle1)==idle1);
    assert(smp_migrate_tick(&p,0,saved0)==idle0);
    /* The previous CPU has not yet returned to its idle stack. */
    assert(smp_migrate_tick(&p,1,idle1)==idle1);
    assert(smp_migrate_tick(&p,0,idle0)==idle0);
    assert(smp_migrate_tick(&p,1,idle1)==saved0);
    smp_thread_fn fn;void *ctx;
    assert(smp_migrate_entry(&p,1,&fn,&ctx)&&fn==entry);
    assert(smp_migrate_exit(&p,1));
    assert(smp_migrate_tick(&p,1,saved1)==idle1);
    unsigned moves;uint64_t ticks;
    assert(!smp_migrate_collect(&p,t,&moves,&ticks));
    assert(smp_migrate_tick(&p,1,idle1)==idle1);
    assert(smp_migrate_collect(&p,t,&moves,&ticks)&&moves==1&&ticks==2);
    assert(!smp_migrate_collect(&p,t,&moves,&ticks));
    assert(!smp_migrate_set_affinity(&p,t,1));
    smp_migrate_ticket next;
    assert(smp_migrate_spawn(&p,3,entry,0,bootstrap,8,16,&next));
    assert(next.slot==t.slot&&next.generation!=t.generation);
    assert(!smp_migrate_set_affinity(&p,t,1));
    return 0;
}
