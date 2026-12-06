#include "acpi_s3_transaction.h"
int acpi_s3_finish(acpi_s3_transaction *t){
    if(!t||t->busy||!t->prepared||!t->devices)return 0;
    t->busy=1;
    if(t->saved.armed&&!acpi_facs_restore(t->facs,t->facs_size,&t->saved)){
        t->busy=0;return 0;
    }
    if(!acpi_resume_devices(t->devices)){t->busy=0;return 0;}
    t->prepared=0;t->devices=0;t->facs=0;t->facs_size=0;t->busy=0;return 1;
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
