#include "aml.h"
typedef struct {const uint8_t *p,*end; unsigned *budget;const aml_path *scope;} cursor;
typedef struct {uint64_t arg[7],local[8];unsigned argc;} frame;
static int byte(cursor *c,uint8_t *v){if(c->p==c->end||!(*c->budget))return 0;--*c->budget;*v=*c->p++;return 1;}
static int seg(cursor *c,uint32_t *n){
    uint8_t x;*n=0;
    for(unsigned i=0;i<4;i++){if(!byte(c,&x)||!((x>='A'&&x<='Z')||x=='_'||(i&&x>='0'&&x<='9')))return 0;*n|=(uint32_t)x<<(8*i);}
    return 1;
}
static void path_copy(aml_path *d,const aml_path *s){
    d->depth=s?s->depth:0;for(unsigned i=0;i<d->depth;i++)d->seg[i]=s->seg[i];
}
static int name(cursor *c,aml_path *n,unsigned *search){
    path_copy(n,c->scope);uint8_t x;unsigned count=1,explicit_path=0;
    if(c->p!=c->end&&*c->p==0x5c){if(!byte(c,&x))return 0;n->depth=0;explicit_path=1;}
    else while(c->p!=c->end&&*c->p==0x5e){if(!byte(c,&x)||!n->depth)return 0;n->depth--;explicit_path=1;}
    if(c->p==c->end)return 0;
    if(*c->p==0x2e){if(!byte(c,&x))return 0;count=2;}
    else if(*c->p==0x2f){if(!byte(c,&x)||!byte(c,&x)||!x)return 0;count=x;}
    if(count>AML_MAX_DEPTH-n->depth)return 0;
    for(unsigned i=0;i<count;i++)if(!seg(c,&n->seg[n->depth++]))return 0;
    if(search)*search=!explicit_path&&count==1;
    return 1;
}
static uint32_t key(const char n[4]){return (uint8_t)n[0]|(uint32_t)(uint8_t)n[1]<<8|(uint32_t)(uint8_t)n[2]<<16|(uint32_t)(uint8_t)n[3]<<24;}
static int equal_path(const aml_path *a,const aml_path *b){
    if(a->depth!=b->depth)return 0;
    for(unsigned i=0;i<a->depth;i++)if(a->seg[i]!=b->seg[i])return 0;
    return 1;
}
static const aml_object *find(const aml_namespace *ns,const aml_path *n){
    for(unsigned i=0;i<ns->count;i++)if(equal_path(&ns->objects[i].path,n))return &ns->objects[i];
    return 0;
}
static const aml_object *resolve(const aml_namespace *ns,aml_path *n,unsigned search){
    for(;;){
        const aml_object *o=find(ns,n);if(o)return o;
        if(!search||n->depth<2)return 0;
        n->seg[n->depth-2]=n->seg[n->depth-1];n->depth--;
    }
}
static int package(cursor *c,cursor *body){
    const uint8_t *start=c->p;uint8_t x,b;if(!byte(c,&x))return 0;
    unsigned extra=x>>6;size_t len=extra?x&15:x&63;
    if(extra&&(x&0x30))return 0;
    for(unsigned i=0;i<extra;i++){if(!byte(c,&b))return 0;len|=(size_t)b<<(4+8*i);}
    if(len<(size_t)(c->p-start)||len>(size_t)(c->end-start))return 0;
    *body=(cursor){c->p,start+len,c->budget,c->scope};c->p=start+len;return 1;
}
static int integer(cursor *c,uint64_t *v){
    uint8_t op,b;if(!byte(c,&op))return 0;
    if(op==0||op==1||op==0xff){*v=op==0xff?UINT64_MAX:op;return 1;}
    unsigned n=op==0x0a?1:op==0x0b?2:op==0x0c?4:op==0x0e?8:0;
    if(!n)return 0;
    *v=0;for(unsigned i=0;i<n;i++){if(!byte(c,&b))return 0;*v|=(uint64_t)b<<(8*i);}return 1;
}
void aml_bind_region_io(aml_namespace *ns,const aml_region_io *io){if(ns)ns->io=io;}
/* Region type 3, Field type 4. ByteAcc/AnyAcc, Preserve only.
 * All accesses go through caller callbacks; no direct port or MMIO access. */
static int field_access(const aml_namespace *ns,const aml_object *f,uint64_t *value,int write){
    if(!ns->io||!ns->io->read||(write&&!ns->io->write)||f->region>=ns->count)return 0;
    const aml_object *r=&ns->objects[f->region];
    if(r->method!=3||!f->bit_length||f->bit_length>64||
       (uint64_t)f->bit_offset+f->bit_length>r->length*8u)return 0;
    unsigned done=0;uint64_t result=0;
    while(done<f->bit_length){
        unsigned pos=f->bit_offset+done,shift=pos%8,take=8-shift;
        if(take>f->bit_length-done)take=f->bit_length-done;
        uint8_t mask=(uint8_t)(((1u<<take)-1u)<<shift),byte_value=0;
        uint64_t address=r->address+pos/8;
        if(!write||mask!=255){
            if(!ns->io->read(ns->io->ctx,r->space,address,&byte_value))return 0;
        }
        if(write){
            byte_value=(uint8_t)((byte_value&~mask)|(((*value>>done)<<shift)&mask));
            if(!ns->io->write(ns->io->ctx,r->space,address,byte_value))return 0;
        }else result|=(uint64_t)((byte_value&mask)>>shift)<<done;
        done+=take;
    }
    if(!write)*value=result;
    return 1;
}
static int expr(const aml_namespace *,cursor *,frame *,unsigned,aml_value *);
static int call(const aml_namespace *,const aml_object *,const uint64_t *,unsigned,unsigned *,unsigned,aml_value *);
/* Freestanding kernel: avoid compiler-emitted libc memcpy for AML values. */
static void copy_value(aml_value *dst,const aml_value *src){
    volatile unsigned char *d=(volatile unsigned char *)dst;
    const volatile unsigned char *s=(const volatile unsigned char *)src;
    for(size_t i=0;i<sizeof(*dst);i++)d[i]=s[i];
}
static void clear_value(aml_value *v){
    volatile uint8_t *p=(volatile uint8_t *)v;
    for(size_t i=0;i<sizeof(*v);i++)p[i]=0;
}
static int scalar(const aml_namespace *ns,cursor *c,frame *f,unsigned d,uint64_t *x){
    aml_value v;if(!expr(ns,c,f,d,&v)||v.count!=1||v.is_package||v.is_string||v.is_buffer||v.reg_mask)return 0;*x=v.item[0];return 1;
}
static int to_integer(const aml_value *src,uint64_t *value){
    if(!src||!value||src->count!=1||src->is_package||src->reg_mask)return 0;
    if(src->is_buffer){
        if(!src->buffer_length)return 0;
        uint64_t n=0;unsigned count=src->buffer_length<8?src->buffer_length:8;
        for(unsigned i=0;i<count;i++)n|=(uint64_t)src->buffer[i]<<(8*i);
        *value=n;return 1;
    }
    if(!src->is_string){*value=src->item[0];return 1;}
    if(!src->string_length)return 0;
    unsigned base=10,index=0;
    if(src->string_length>=2&&src->string[0]=='0'&&src->string[1]=='x'){
        base=16;index=2;if(index==src->string_length)return 0;
    }
    uint64_t n=0;
    for(;index<src->string_length;index++){
        unsigned char ch=(unsigned char)src->string[index];unsigned digit;
        if(ch>='0'&&ch<='9')digit=ch-'0';
        else if(base==16&&ch>='a'&&ch<='f')digit=ch-'a'+10;
        else if(base==16&&ch>='A'&&ch<='F')digit=ch-'A'+10;
        else return 0;
        if(digit>=base||n>(UINT64_MAX-digit)/base)return 0;
        n=n*base+digit;
    }
    *value=n;return 1;
}
static int target(const aml_namespace *ns,cursor *c,frame *f,uint64_t v){
    uint8_t x;if(!byte(c,&x))return 0;
    if(x==0)return 1;
    if(!f)return 0;
    if(x>=0x60&&x<=0x67){f->local[x-0x60]=v;return 1;}
    if(x>=0x68&&x<0x68+f->argc){f->arg[x-0x68]=v;return 1;}
    --c->p;aml_path n;unsigned search;if(!name(c,&n,&search))return 0;
    const aml_object *o=resolve(ns,&n,search);
    return o&&o->method==4&&field_access(ns,o,&v,1);
}
static int expr(const aml_namespace *ns,cursor *c,frame *f,unsigned d,aml_value *v){
    if(d>16||c->p==c->end)return 0;
    clear_value(v);uint8_t op=*c->p;v->count=1;
    if(op==0||op==1||op==0xff||op==0x0a||op==0x0b||op==0x0c||op==0x0e)return integer(c,&v->item[0]);
    if(op==0x0d){
        if(!byte(c,&op))return 0;
        unsigned length=0;uint8_t ch;
        for(;;){
            if(!byte(c,&ch))return 0;
            if(!ch)break;
            if(length>=AML_MAX_STRING-1)return 0;
            v->string[length++]=(char)ch;
        }
        v->string[length]=0;v->string_length=length;v->is_string=1;v->item[0]=0;return 1;
    }
    if(op==0x11){
        /* Recognize the restricted Generic Register resource template first.
         * Other buffers are retained as bounded inert data, never executed. */
        cursor raw,p;uint64_t len;uint8_t data[17];
        if(!byte(c,&op)||!package(c,&raw))return 0;
        p=raw;
        if(!scalar(ns,&p,f,d+1,&len)||len>AML_MAX_BUFFER)return 0;
        size_t bytes=(size_t)(p.end-p.p);
        if(bytes>len)return 0;
        if(len==17&&bytes==17){
            unsigned sum=0;
            for(unsigned i=0;i<17;i++){data[i]=p.p[i];sum+=data[i];}
            if(data[0]==0x82&&data[1]==12&&!data[2]&&data[15]==0x79&&
               (!data[16]||!(sum&255))){
                for(unsigned i=0;i<17;i++)if(!byte(&p,&data[i]))return 0;
                v->reg_mask=1;v->reg_meta[0]=(uint32_t)data[3]|(uint32_t)data[4]<<8|
                                             (uint32_t)data[5]<<16|(uint32_t)data[6]<<24;
                v->item[0]=0;for(unsigned i=0;i<8;i++)v->item[0]|=(uint64_t)data[7+i]<<(8*i);
                return 1;
            }
        }
        for(size_t i=0;i<bytes;i++)if(!byte(&p,&v->buffer[i]))return 0;
        v->buffer_length=(unsigned)len;v->is_buffer=1;v->item[0]=0;return p.p==p.end;
    }
    if(op==0x5b){
        uint8_t ext;uint64_t a,r=0;
        if(!byte(c,&op)||!byte(c,&ext)||!scalar(ns,c,f,d+1,&a))return 0;
        if(ext==0x28){
            uint64_t scale=1;
            for(unsigned i=0;i<16;i++){
                unsigned digit=(unsigned)((a>>(4*i))&15u);
                if(digit>9||r>UINT64_MAX-digit*scale)return 0;
                r+=digit*scale;scale*=10;
            }
        }else if(ext==0x29){
            if(a>9999999999999999ull)return 0;
            for(unsigned i=0;i<16;i++){r|=(a%10)<<(4*i);a/=10;}
        }else return 0;
        if(!target(ns,c,f,r))return 0;
        v->item[0]=r;return 1;
    }
    if(op==0x12){
        cursor p;uint8_t n;if(!byte(c,&op)||!package(c,&p)||!byte(&p,&n)||n>AML_MAX_PACKAGE)return 0;
        v->count=n;v->is_package=1;
        for(unsigned i=0;i<n;i++){
            aml_value x;if(!expr(ns,&p,f,d+1,&x)||x.count!=1||x.is_package||x.is_string||x.is_buffer)return 0;
            v->item[i]=x.item[0];
            if(x.reg_mask){v->reg_mask|=1u<<i;v->reg_meta[i]=x.reg_meta[0];}
        }
        return p.p==p.end;
    }
    if(op>=0x60&&op<=0x6e){
        if(!f||!byte(c,&op))return 0;
        if(op<=0x67)v->item[0]=f->local[op-0x60];
        else if(op-0x68u<f->argc)v->item[0]=f->arg[op-0x68];else return 0;
        return 1;
    }
    if(op==0x92&&c->end-c->p>=2&&
       (c->p[1]==0x93||c->p[1]==0x94||c->p[1]==0x95)){
        uint8_t compare;uint64_t a,b;
        if(!byte(c,&op)||!byte(c,&compare)||!scalar(ns,c,f,d+1,&a)||!scalar(ns,c,f,d+1,&b))return 0;
        int result=compare==0x93?(a!=b):compare==0x94?(a<=b):(a>=b);
        v->item[0]=result?UINT64_MAX:0;return 1;
    }
    if(op==0x80||op==0x92){
        uint64_t a;if(!byte(c,&op)||!scalar(ns,c,f,d+1,&a))return 0;
        v->item[0]=op==0x80?~a:(a?0:UINT64_MAX);
        return op==0x92||target(ns,c,f,v->item[0]);
    }
    if(op==0x90||op==0x91){
        uint64_t a,b;if(!byte(c,&op)||!scalar(ns,c,f,d+1,&a)||!scalar(ns,c,f,d+1,&b))return 0;
        v->item[0]=(op==0x90?(a&&b):(a||b))?UINT64_MAX:0;return 1;
    }
    if(op==0x78||op==0x85){
        uint64_t a,b;if(!byte(c,&op)||!scalar(ns,c,f,d+1,&a)||!scalar(ns,c,f,d+1,&b)||!b)return 0;
        if(op==0x78){if(!target(ns,c,f,a%b)||!target(ns,c,f,a/b))return 0;v->item[0]=a/b;}
        else{v->item[0]=a%b;if(!target(ns,c,f,v->item[0]))return 0;}return 1;
    }
    if(op==0x81||op==0x82){
        uint64_t a;if(!byte(c,&op)||!scalar(ns,c,f,d+1,&a))return 0;
        uint64_t bit=0;
        if(a){
            if(op==0x81){while(a>>1){a>>=1;bit++;}}
            else {while(!(a&1)){a>>=1;bit++;}}
            bit++;
        }
        v->item[0]=bit;return target(ns,c,f,bit);
    }
    if(op==0x99){
        aml_value src;uint64_t n;
        if(!byte(c,&op)||!expr(ns,c,f,d+1,&src)||!to_integer(&src,&n)||!target(ns,c,f,n))return 0;
        v->item[0]=n;return 1;
    }
    if(op==0x75||op==0x76){
        uint8_t slot;if(!byte(c,&op)||!byte(c,&slot)||!f)return 0;
        uint64_t *a=0;
        if(slot>=0x60&&slot<=0x67)a=&f->local[slot-0x60];
        else if(slot>=0x68&&slot-0x68u<f->argc)a=&f->arg[slot-0x68];
        if(!a)return 0;
        *a=op==0x75?*a+1:*a-1;v->item[0]=*a;return 1;
    }
    if(op==0x72||op==0x74||op==0x77||op==0x79||op==0x7a||op==0x7b||op==0x7d||op==0x7f||op==0x93||op==0x94||op==0x95){
        uint64_t a,b,r;if(!byte(c,&op)||!scalar(ns,c,f,d+1,&a)||!scalar(ns,c,f,d+1,&b))return 0;
        switch(op){case 0x72:r=a+b;break;case 0x74:r=a-b;break;case 0x77:r=a*b;break;case 0x79:r=b<64?a<<b:0;break;case 0x7a:r=b<64?a>>b:0;break;case 0x7b:r=a&b;break;case 0x7d:r=a|b;break;case 0x7f:r=a^b;break;case 0x93:r=a==b?UINT64_MAX:0;break;case 0x94:r=a>b?UINT64_MAX:0;break;default:r=a<b?UINT64_MAX:0;break;}
        if(op<0x90&&!target(ns,c,f,r))return 0;
        v->item[0]=r;return 1;
    }
    aml_path n;unsigned search;if(!name(c,&n,&search))return 0;
    const aml_object *o=resolve(ns,&n,search);if(!o||o->method==2||o->method==3)return 0;
    if(o->method==4)return field_access(ns,o,&v->item[0],0);
    if(o->method==1){uint64_t args[7];for(unsigned i=0;i<o->argc;i++)if(!scalar(ns,c,f,d+1,&args[i]))return 0;return call(ns,o,args,o->argc,c->budget,d+1,v);}
    copy_value(v,&o->value);return 1;
}
static int field_bits(cursor *c,unsigned *v){
    uint8_t x,b;if(!byte(c,&x))return 0;
    unsigned extra=x>>6;*v=extra?x&15:x&63;
    if(extra&&(x&0x30))return 0;
    for(unsigned i=0;i<extra;i++){if(!byte(c,&b))return 0;*v|=(unsigned)b<<(4+8*i);}
    return 1;
}
static int load_region(aml_namespace *ns,cursor *c){
    aml_path n;uint8_t space;uint64_t address,length;
    if(ns->count>=AML_MAX_OBJECTS||!name(c,&n,0)||find(ns,&n)||!byte(c,&space)||space>1||
       !scalar(ns,c,0,0,&address)||!scalar(ns,c,0,0,&length)||!length||length>4096||
       address>UINT64_MAX-(length-1)||(space==1&&address+length-1>65535))return 0;
    aml_object *o=&ns->objects[ns->count++];
    path_copy(&o->path,&n);o->method=3;o->argc=0;o->address=address;o->length=(size_t)length;o->space=space;
    return 1;
}
static int load_field(aml_namespace *ns,cursor *c){
    cursor p;aml_path n;unsigned search;uint8_t flags;
    if(!package(c,&p)||!name(&p,&n,&search)||!byte(&p,&flags)||flags>1)return 0;
    const aml_object *r=resolve(ns,&n,search);if(!r||r->method!=3)return 0;
    unsigned pos=0;
    while(p.p!=p.end){
        unsigned bits;uint8_t x=*p.p;
        if(x==0){
            if(!byte(&p,&x)||!field_bits(&p,&bits)||bits>r->length*8u-pos)return 0;
        }else{
            path_copy(&n,p.scope);
            if(ns->count>=AML_MAX_OBJECTS||n.depth>=AML_MAX_DEPTH||!seg(&p,&n.seg[n.depth++])||
               find(ns,&n)||!field_bits(&p,&bits)||!bits||bits>64||bits>r->length*8u-pos)return 0;
            aml_object *f=&ns->objects[ns->count++];
            path_copy(&f->path,&n);f->method=4;f->argc=0;f->region=(unsigned)(r-ns->objects);
            f->bit_offset=pos;f->bit_length=bits;
        }
        pos+=bits;
    }
    return 1;
}
/* Bounded namespace declarations: Scope and Device containers, Name and
 * Method. Hardware fields and unknown syntax fail closed. Scope reopening
 * is allowed; duplicate Device/Name/Method definitions are rejected. */
static int load_terms(aml_namespace *ns,cursor *c,unsigned depth){
    if(depth>AML_MAX_DEPTH)return 0;
    while(c->p!=c->end){
        uint8_t op;aml_path n;cursor p;
        if(!byte(c,&op))return 0;
        if(op==0xa3)continue;
        if(op==0x5b){
            if(!byte(c,&op))return 0;
            if(op==0x80){if(!load_region(ns,c))return 0;continue;}
            if(op==0x81){if(!load_field(ns,c))return 0;continue;}
            if(op!=0x82&&op!=0x83)return 0;
        }
        if(op==0x10||op==0x82||op==0x83){
            unsigned device=op!=0x10;
            if(!package(c,&p)||!name(&p,&n,0))return 0;
            unsigned procid=0;
            if(op==0x83){uint8_t x;if(!byte(&p,&x))return 0;procid=x;for(unsigned j=0;j<5;j++)if(!byte(&p,&x))return 0;}
            const aml_object *old=find(ns,&n);
            if(old&&(device||old->method!=2))return 0;
            if(!old){
                if(ns->count>=AML_MAX_OBJECTS)return 0;
                aml_object *o=&ns->objects[ns->count++];
                path_copy(&o->path,&n);o->method=2;o->argc=0;o->body=0;o->length=0;o->processor=op==0x83;o->processor_id=procid;
            }
            p.scope=&n;if(!load_terms(ns,&p,depth+1))return 0;
            continue;
        }
        if(ns->count>=AML_MAX_OBJECTS)return 0;
        aml_object *o=&ns->objects[ns->count];
        o->method=0;o->argc=0;o->length=0;o->body=0;
        if(op==0x08){
            clear_value(&o->value);
            if(!name(c,&n,0)||find(ns,&n)||!expr(ns,c,0,0,&o->value))return 0;
        }else if(op==0x14){
            uint8_t flags;if(!package(c,&p)||!name(&p,&n,0)||find(ns,&n)||!byte(&p,&flags))return 0;
            o->method=1;o->argc=flags&7;o->body=p.p;o->length=(size_t)(p.end-p.p);
        }else return 0;
        path_copy(&o->path,&n);ns->count++;
    }
    return 1;
}
int aml_load_table(aml_namespace *ns,const uint8_t *data,size_t len){
    if(!ns||!data||len>65536||ns->count>AML_MAX_OBJECTS)return 0;
    unsigned original_count=ns->count;
    const aml_region_io *io=ns->io;
    /* Declarations may evaluate expressions. Never permit firmware I/O
     * while a table is still being validated. */
    ns->io=0;
    unsigned budget=65536;
    cursor c={data,data+len,&budget,0};
    int ok=load_terms(ns,&c,0);
    if(!ok)ns->count=original_count;
    ns->io=io;
    return ok;
}
int aml_load(aml_namespace *ns,const uint8_t *data,size_t len){
    if(!ns)return 0;
    ns->count=0;
    ns->io=0;
    return aml_load_table(ns,data,len);
}
/* Execution status: 0 error, 1 normal, 2 return, 3 break, 4 continue. */
static int execute(const aml_namespace *ns,cursor *c,frame *f,unsigned depth,aml_value *out,unsigned loops){
    if(depth>16)return 0;
    while(c->p!=c->end){
        uint8_t op;if(!byte(c,&op))return 0;
        if(op==0xa4)return expr(ns,c,f,depth+1,out)?2:0;
        if(op==0x70){uint64_t v;if(!scalar(ns,c,f,depth+1,&v)||!target(ns,c,f,v))return 0;continue;}
        if(op==0xa3)continue;
        if(op==0xa5)return loops?3:0;
        if(op==0x9f)return loops?4:0;
        if(op==0xa0){
            cursor p;uint64_t cond;if(!package(c,&p)||!scalar(ns,&p,f,depth+1,&cond))return 0;
            int r=cond?execute(ns,&p,f,depth+1,out,loops):1;
            if(r!=1)return r;
            if(c->p!=c->end&&*c->p==0xa1){if(!byte(c,&op)||!package(c,&p))return 0;if(!cond){r=execute(ns,&p,f,depth+1,out,loops);if(r!=1)return r;}}
            continue;
        }
        if(op==0xa2){
            cursor body;if(!package(c,&body))return 0;
            for(;;){cursor p=body;uint64_t cond;if(!scalar(ns,&p,f,depth+1,&cond))return 0;if(!cond)break;
                int r=execute(ns,&p,f,depth+1,out,loops+1);if(r==3)break;if(r!=1&&r!=4)return r;
            }continue;
        }
        /* Arithmetic used as a statement (e.g. Add(Local0,One,Local0)). */
        --c->p;aml_value ignored;if(!expr(ns,c,f,depth+1,&ignored))return 0;
    }
    return 1;
}
static int call(const aml_namespace *ns,const aml_object *o,const uint64_t *args,unsigned argc,unsigned *budget,unsigned depth,aml_value *out){
    if(depth>16||!o->method||argc!=o->argc)return 0;
    aml_path parent;path_copy(&parent,&o->path);parent.depth--;
    cursor c={o->body,o->body+o->length,budget,&parent};frame f;
    f.argc=argc;for(unsigned i=0;i<7;i++)f.arg[i]=i<argc?args[i]:0;for(unsigned i=0;i<8;i++)f.local[i]=0;
    int result=execute(ns,&c,&f,depth+1,out,0);
    if(result==2)return 1;
    /* AML methods need not contain ReturnOp. Their implicit result is
     * Uninitialized; expose that as integer zero to this bounded evaluator. */
    if(result==1){clear_value(out);out->count=1;out->item[0]=0;return 1;}
    return 0;
}
int aml_eval_path(const aml_namespace *ns,const char *segments,unsigned count,const uint64_t *args,unsigned argc,aml_value *out){
    if(!ns||!segments||!count||count>AML_MAX_DEPTH||!out||argc>7||(argc&&!args))return 0;
    aml_path p;p.depth=count;for(unsigned i=0;i<count;i++)p.seg[i]=key(segments+4*i);
    const aml_object *o=find(ns,&p);if(!o||o->method==2||o->method==3||argc!=o->argc)return 0;
    if(o->method==4){clear_value(out);out->count=1;return field_access(ns,o,&out->item[0],0);}
    if(!o->method){copy_value(out,&o->value);return 1;}
    unsigned budget=4096;return call(ns,o,args,argc,&budget,0,out);
}
int aml_eval(const aml_namespace *ns,const char n[4],const uint64_t *args,unsigned argc,aml_value *out){
    return aml_eval_path(ns,n,1,args,argc,out);
}
int aml_eval_optional_method(const aml_namespace *ns,const char n[4],const uint64_t *args,unsigned argc,aml_value *out,int *called){
    if(called)*called=0;
    if(!ns||!n||!out||argc>7||(argc&&!args))return 0;
    aml_path p={0};p.depth=1;p.seg[0]=key(n);
    const aml_object *o=find(ns,&p);
    if(!o)return 1;
    if(o->method!=1||argc!=o->argc)return 0;
    if(called)*called=1;
    unsigned budget=4096;return call(ns,o,args,argc,&budget,0,out);
}
int aml_sleep_types(const aml_namespace *ns,unsigned state,unsigned *a,unsigned *b){
    if(state>5||!a||!b)return 0;
    char n[]={'_','S',(char)('0'+state),'_'};aml_value v;
    if(!aml_eval(ns,n,0,0,&v)||!v.is_package||v.is_string||v.count<2||(v.reg_mask&3)||v.item[0]>7||v.item[1]>7)return 0;
    *a=(unsigned)v.item[0];*b=(unsigned)v.item[1];return 1;
}
