#include "acpi_s3_transaction.h"
static int finish(acpi_s3_transaction *t,int woke){
    if(!t||t->busy||!t->prepared||!t->devices)return 0;
    if((t->woke||t->issued)&&!woke)return 0;
    t->busy=1;
    if(woke)t->woke=1;
    if(woke&&t->aps&&!acpi_ap_restart_run(t->aps,t->targets,t->restart_ops,t->restart_timeout)){
        t->busy=0;return 0;
    }
    if(t->saved.armed&&!acpi_facs_restore(t->facs,t->facs_size,&t->saved)){
        t->busy=0;return 0;
    }
    if(!acpi_resume_devices(t->devices)){t->busy=0;return 0;}
    t->prepared=0;t->devices=0;t->facs=0;t->facs_size=0;t->aps=0;t->targets=0;t->restart_ops=0;t->restart_timeout=0;t->woke=0;t->issued=0;t->busy=0;return 1;
}
int acpi_s3_finish(acpi_s3_transaction *t){return finish(t,0);}
int acpi_s3_finish_after_wake(acpi_s3_transaction *t){return finish(t,1);}
int acpi_s3_bind_aps(acpi_s3_transaction *t,acpi_ap_restart_state *s,
    const acpi_ap_restart_target *targets,const acpi_ap_restart_ops *ops,uint64_t timeout){
    if(!t||!t->prepared||t->busy||t->woke||t->issued||t->aps||!s||!s->prepared||s->launched||s->uncertain||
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

/* PM1 status ports address the first half of a four-byte event block.
 * Control blocks are two bytes. All blocks must be disjoint. */
static int pm_overlap(unsigned a,unsigned size_a,unsigned b,unsigned size_b){
    return a<b+size_b&&b<a+size_a;
}
static int fixed_ports_valid(const acpi_fixed_sleep_config *c){
    if(!c||c->type_a>7||c->type_b>7||!c->control_a||!c->status_a||
       (!!c->control_b!=!!c->status_b))return 0;
    unsigned ports[]={c->control_a,c->status_a,c->control_b,c->status_b};
    unsigned sizes[]={2,4,2,4};
    for(unsigned i=0;i<4;i++){
        if(!ports[i])continue;
        if(ports[i]+sizes[i]>0x10000)return 0;
        for(unsigned j=0;j<i;j++)
            if(ports[j]&&pm_overlap(ports[i],sizes[i],ports[j],sizes[j]))return 0;
    }
    return 1;
}
int acpi_s3_request(acpi_s3_transaction *t,const acpi_fixed_sleep_config *c,
                    const acpi_pm_io *io,void (*flush_caches)(void *)){
    const uint16_t wake=1u<<15, enable=1u<<13, sleep_bits=0x3c00;
    if(!t||!t->prepared||t->busy||t->issued||t->woke||!t->saved.armed||!t->devices||
       !fixed_ports_valid(c)||!io||!io->read||!io->write||!flush_caches)return 0;
    acpi_resume_registry *r=t->devices;
    if(r->busy||!r->count||r->count>ACPI_RESUME_MAX_DEVICES||
       r->asleep!=(UINT32_MAX>>(32-r->count)))return 0;
    uint16_t a=io->read(io->ctx,c->control_a);
    uint16_t b=c->control_b?io->read(io->ctx,c->control_b):0;
    if(a==UINT16_MAX||!(a&1)||b==UINT16_MAX||
       io->read(io->ctx,c->status_a)==UINT16_MAX||
       (c->status_b&&io->read(io->ctx,c->status_b)==UINT16_MAX))return 0;
    t->busy=1;
    a=(uint16_t)((a&~sleep_bits)|(c->type_a<<10));
    b=(uint16_t)((b&~sleep_bits)|(c->type_b<<10));
    io->write(io->ctx,c->status_a,wake);
    if(c->status_b)io->write(io->ctx,c->status_b,wake);
    io->write(io->ctx,c->control_a,a);
    if(c->control_b)io->write(io->ctx,c->control_b,b);
    /* Firmware may transfer control away during either enable write.
     * Publish the retained state before the last cache write-back. */
    t->issued=1;
    t->busy=0;
    flush_caches(io->ctx);
    io->write(io->ctx,c->control_a,a|enable);
    if(c->control_b)io->write(io->ctx,c->control_b,b|enable);
    return 1;
}
