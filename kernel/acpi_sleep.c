#include "acpi_sleep.h"
int acpi_sleep_transition(const acpi_sleep_ops *o,unsigned state,unsigned a,unsigned b){
    if(!o||!o->prepare||!o->enter||!o->resume||!o->rollback||(state!=1&&state!=3)||a>7||b>7)return ACPI_SLEEP_UNSUPPORTED;
    if(!o->prepare(o->ctx,state)){o->rollback(o->ctx,state);return ACPI_SLEEP_FAILED;}
    if(!o->enter(o->ctx,state,a,b)){o->rollback(o->ctx,state);return ACPI_SLEEP_FAILED;}
    if(!o->resume(o->ctx,state)){o->rollback(o->ctx,state);return ACPI_SLEEP_FAILED;}
    return ACPI_SLEEP_RESUMED;
}
int acpi_s1_cycle(const acpi_pm_io *io,const acpi_s1_config *c,unsigned limit){
    const uint16_t wake=0x8000,mask=0x3c00,enable=0x2000;
    if(!io||!io->read||!io->write||!c||!limit||!c->control_a||!c->status_a||c->type_a>7||c->type_b>7||!!c->control_b!=!!c->status_b)return 0;
    if(c->control_a==c->status_a||(c->control_b&&(c->control_b==c->status_b||c->control_b==c->control_a||c->status_b==c->status_a||c->status_b==c->control_a||c->control_b==c->status_a)))return 0;
    uint16_t a=io->read(io->ctx,c->control_a),b=c->control_b?io->read(io->ctx,c->control_b):0;
    if(a==0xffff||!(a&1)||(c->control_b&&b==0xffff))return 0;
    if(io->read(io->ctx,c->status_a)==0xffff||(c->status_b&&io->read(io->ctx,c->status_b)==0xffff))return 0;
    io->write(io->ctx,c->status_a,wake);if(c->status_b)io->write(io->ctx,c->status_b,wake);
    uint16_t ta=(uint16_t)((a&~mask)|(c->type_a<<10)),tb=(uint16_t)((b&~mask)|(c->type_b<<10));
    io->write(io->ctx,c->control_a,ta);if(c->control_b)io->write(io->ctx,c->control_b,tb);
    if(c->control_b)io->write(io->ctx,c->control_b,tb|enable);
    io->write(io->ctx,c->control_a,ta|enable);
    int ok=0;
    while(limit--){
        uint16_t sa=io->read(io->ctx,c->status_a),sb=c->status_b?io->read(io->ctx,c->status_b):0;
        if(sa==0xffff||sb==0xffff)break;
        if((sa|sb)&wake){ok=1;break;}
        if(io->relax)io->relax(io->ctx);
    }
    io->write(io->ctx,c->control_a,a&~enable);if(c->control_b)io->write(io->ctx,c->control_b,b&~enable);
    if(ok){io->write(io->ctx,c->status_a,wake);if(c->status_b)io->write(io->ctx,c->status_b,wake);}
    return ok;
}
