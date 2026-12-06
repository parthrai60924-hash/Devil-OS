#include "acpi_s3_transaction.h"
static int finish(acpi_s3_transaction *t,int woke){
    if(!t||t->busy||!t->prepared||!t->devices)return 0;
    if(t->woke&&!woke)return 0;
    t->busy=1;
    if(woke)t->woke=1;
    if(woke&&t->aps&&!acpi_ap_restart_run(t->aps,t->targets,t->restart_ops,t->restart_timeout)){
        t->busy=0;return 0;
    }
    if(t->saved.armed&&!acpi_facs_restore(t->facs,t->facs_size,&t->saved)){
        t->busy=0;return 0;
    }
    if(!acpi_resume_devices(t->devices)){t->busy=0;return 0;}
    t->prepared=0;t->devices=0;t->facs=0;t->facs_size=0;t->aps=0;t->targets=0;t->restart_ops=0;t->restart_timeout=0;t->woke=0;t->busy=0;return 1;
}
int acpi_s3_finish(acpi_s3_transaction *t){return finish(t,0);}
int acpi_s3_finish_after_wake(acpi_s3_transaction *t){return finish(t,1);}
int acpi_s3_bind_aps(acpi_s3_transaction *t,acpi_ap_restart_state *s,
    const acpi_ap_restart_target *targets,const acpi_ap_restart_ops *ops,uint64_t timeout){
    if(!t||!t->prepared||t->busy||t->aps||!s||!s->prepared||s->launched||s->uncertain||
       !targets||!ops||!ops->stopped||!ops->launch||!ops->online||!ops->now_us||!timeout||timeout>5000000)return 0;
    t->aps=s;t->targets=targets;t->restart_ops=ops;t->restart_timeout=timeout;return 1;
}
int acpi_s3_prepare(acpi_s3_transaction *t,acpi_resume_registry *r,
    volatile uint8_t *facs,size_t n,void *trampoline,size_t cap,
    uint32_t phys,uint32_t cr3,uint64_t stack,uint64_t entry){
    if(!t||!r||!facs||n<64||t->busy||t->prepared||t->saved.armed||r->busy||r->asleep||!r->count)return 0;
    if(!acpi_s3_build(trampoline,cap,phys,cr3,stack,entry))return 0;
    t->busy=1;t->prepared=1;t->devices=r;t->facs=facs;t->facs_size=n;
    if(!acpi_resume_suspend(r)){
        t->busy=0;(void)acpi_s3_finish(t);return 0;
    }
    if(!acpi_facs_arm(facs,n,phys,&t->saved)){
        t->busy=0;(void)acpi_s3_finish(t);return 0;
    }
    t->busy=0;return 1;
}
