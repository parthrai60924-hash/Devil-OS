#include "acpi_cppc.h"
static uint64_t mask(unsigned width){return width==64?UINT64_MAX:(UINT64_C(1)<<width)-1;}
static int decode(const aml_value *v,unsigned i,acpi_cppc_field *f){
    if(i>=v->count)return 0;
    f->value=v->item[i];f->bytes=0;f->width=0;f->shift=0;
    if(!(v->reg_mask&(1u<<i)))return f->value<=UINT32_MAX;
    uint32_t m=v->reg_meta[i];
    unsigned space=m&255,width=(m>>8)&255,shift=(m>>16)&255,access=m>>24;
    if(space||!width||width>32||shift>63||width+shift>64||access>4||!f->value)return 0;
    unsigned bytes=access?1u<<(access-1):1u;
    if(!access)while(bytes*8<width+shift)bytes*=2;
    if(width+shift>bytes*8||f->value%bytes||f->value>UINT64_MAX-(bytes-1))return 0;
    f->bytes=bytes;f->width=width;f->shift=shift;return 1;
}
static int read_field(const acpi_cppc *c,unsigned i,uint32_t *out){
    const acpi_cppc_field *f=&c->field[i];
    uint64_t value=f->value;
    if(f->bytes){
        if(c->pcc){if(!acpi_pcc_payload_read(c->pcc,f->value,f->bytes,&value))return 0;}
        else if(!c->io.read(c->io.ctx,f->value,f->bytes,&value))return 0;
        value=(value>>f->shift)&mask(f->width);
    }
    if(value>UINT32_MAX)return 0;
    *out=(uint32_t)value;return 1;
}
int acpi_cppc_read(const acpi_cppc *c,acpi_cppc_info *out){
    acpi_cppc_info i;uint32_t enabled;
    if(!c||!c->ready||!out||(c->pcc&&!acpi_pcc_command(c->pcc,0))||
       !read_field(c,CPPC_ENABLE,&enabled)||enabled!=1||
       !read_field(c,CPPC_HIGH,&i.highest)||!read_field(c,CPPC_NOMINAL,&i.nominal)||
       !read_field(c,CPPC_NONLINEAR,&i.nonlinear)||!read_field(c,CPPC_LOW,&i.lowest)||
       !read_field(c,CPPC_DESIRED,&i.desired)||!read_field(c,CPPC_MIN,&i.min)||
       !read_field(c,CPPC_MAX,&i.max))return 0;
    if(!i.lowest||i.lowest>i.nonlinear||i.nonlinear>i.nominal||i.nominal>i.highest||
       i.min<i.lowest||i.max>i.highest||i.min>i.max)return 0;
    *out=i;return 1;
}
static const unsigned index[CPPC_FIELDS]={2,3,4,5,7,8,9,16};
static int valid_package(const aml_value *v){
    return v&&v->is_package&&v->count>=17&&v->count<=AML_MAX_PACKAGE&&!(v->reg_mask&3)&&
        v->item[0]==v->count&&((v->item[1]==1&&v->count==17)||(v->item[1]==2&&v->count==21)||(v->item[1]==3&&v->count==23));
}
int acpi_cppc_open(acpi_cppc *out,const aml_value *v,const acpi_cppc_io *io){
    if(!out)return 0;
    out->ready=0;out->pcc=0;
    if(!valid_package(v)||!io||!io->read)return 0;
    for(unsigned i=0;i<CPPC_FIELDS;i++)if(!decode(v,index[i],&out->field[i]))return 0;
    if(!out->field[CPPC_DESIRED].bytes)return 0;
    out->io.ctx=io->ctx;out->io.read=io->read;out->io.write=io->write;
    out->ready=1;acpi_cppc_info info;
    if(!acpi_cppc_read(out,&info)){out->ready=0;return 0;}
    return 1;
}
/* Restrict the transport to byte-aligned scalar registers in one subspace.
 * No mixed physical/PCC addresses, and no inferred performance-domain mapping. */
int acpi_cppc_open_pcc(acpi_cppc *out,const aml_value *v,acpi_pcc *pcc){
    if(!out)return 0;
    out->ready=0;out->pcc=0;
    if(!valid_package(v)||!pcc||!pcc->ready||pcc->failed||pcc->type>=4||pcc->length<pcc->header)return 0;
    for(unsigned i=0;i<CPPC_FIELDS;i++){
        unsigned j=index[i];acpi_cppc_field *f=&out->field[i];
        f->value=v->item[j];f->width=0;f->shift=0;f->bytes=0;
        if(!(v->reg_mask&(1u<<j))){if(f->value>UINT32_MAX)return 0;continue;}
        uint32_t m=v->reg_meta[j];unsigned width=(m>>8)&255;
        if((m&255)!=10||((m>>16)&255)||(m>>24)!=pcc->id||
           !(width==8||width==16||width==32))return 0;
        unsigned bytes=width/8;
        if(f->value%bytes||f->value>pcc->length-pcc->header||bytes>pcc->length-pcc->header-f->value)return 0;
        f->width=width;f->bytes=bytes;
    }
    if(!out->field[CPPC_DESIRED].bytes)return 0;
    out->io.ctx=0;out->io.read=0;out->io.write=0;out->pcc=pcc;out->ready=1;
    acpi_cppc_info info;if(!acpi_cppc_read(out,&info)){out->ready=0;return 0;}
    return 1;
}
int acpi_cppc_set_desired(const acpi_cppc *c,uint32_t target){
    acpi_cppc_info info;
    if(!c||(!c->pcc&&!c->io.write)||!acpi_cppc_read(c,&info)||target<info.min||target>info.max)return 0;
    const acpi_cppc_field *f=&c->field[CPPC_DESIRED];
    uint64_t old,verify,bits=mask(f->width);
    if(target>bits)return 0;
    if(c->pcc){
        if(!acpi_pcc_payload_read(c->pcc,f->value,f->bytes,&old))return 0;
        if(old==target)return 1;
        if(!acpi_pcc_payload_write(c->pcc,f->value,f->bytes,target)||!acpi_pcc_command(c->pcc,1)){
            c->pcc->failed=1;return 0;
        }
        return acpi_pcc_command(c->pcc,0)&&acpi_pcc_payload_read(c->pcc,f->value,f->bytes,&verify)&&verify==target;
    }
    if(!c->io.read(c->io.ctx,f->value,f->bytes,&old))return 0;
    uint64_t value=(old&~(bits<<f->shift))|((uint64_t)target<<f->shift);
    if(value==old)return 1;
    return c->io.write(c->io.ctx,f->value,f->bytes,value)&&
           c->io.read(c->io.ctx,f->value,f->bytes,&verify)&&
           ((verify>>f->shift)&bits)==target;
}
