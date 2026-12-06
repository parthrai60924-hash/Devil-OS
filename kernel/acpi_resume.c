#include "acpi_resume.h"
int acpi_resume_add(acpi_resume_registry *r,acpi_resume_device d){
    if(!r||r->busy||r->asleep||r->count>=ACPI_RESUME_MAX_DEVICES||!d.suspend||!d.resume)return 0;
    for(unsigned i=0;i<r->count;i++)if(r->device[i].ctx==d.ctx)return 0;
    r->device[r->count++]=d;return 1;
}
static int resume(acpi_resume_registry *r){
    for(unsigned i=0;i<r->count;i++){
        uint32_t bit=1u<<i;if(!(r->asleep&bit))continue;
        if(!r->device[i].resume(r->device[i].ctx))return 0; /* stop before dependent devices */
        r->asleep&=~bit;
    }
    return 1;
}
int acpi_resume_suspend(acpi_resume_registry *r){
    if(!r||r->busy||r->asleep||r->count>ACPI_RESUME_MAX_DEVICES)return 0;
    r->busy=1;
    for(unsigned i=r->count;i>0;i--){
        unsigned k=i-1;uint32_t bit=1u<<k;
        /* Callback failure must leave the failing device operational. */
        if(!r->device[k].suspend(r->device[k].ctx)){(void)resume(r);r->busy=0;return 0;}
        r->asleep|=bit;
    }
    r->busy=0;return 1;
}
int acpi_resume_devices(acpi_resume_registry *r){
    if(!r||r->busy||r->count>ACPI_RESUME_MAX_DEVICES)return 0;
    r->busy=1;int ok=resume(r);r->busy=0;return ok;
}
