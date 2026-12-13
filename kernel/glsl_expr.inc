/* Small software fragment backend. Each scalar instruction references
 * earlier registers only. Compilation and evaluation have fixed limits. */
typedef struct { unsigned n; unsigned char lane[4]; } value;
typedef struct {
    const char *src;
    devil_gl_fragment code;
    int dynamic;
} parser;

static int ident(char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';
}
static const char *space(const char *s){
    for(;;){
        while(*s==' '||*s=='\t'||*s=='\r'||*s=='\n')s++;
        if(s[0]=='/'&&s[1]=='/'){
            while(*s&&*s!='\n')s++;
        }else if(s[0]=='/'&&s[1]=='*'){
            const char *start=s;
            s+=2;
            while(*s&&!(s[0]=='*'&&s[1]=='/'))s++;
            if(!*s)return start;
            s+=2;
        }else return s;
    }
}
static int take(parser *p,const char *word){
    const char *s=space(p->src);
    int keyword=ident(*word);
    while(*word)if(*word++!=*s++)return 0;
    if(keyword&&ident(*s))return 0;
    p->src=s;
    return 1;
}
static int emit(parser *p,char op,unsigned a,unsigned b,float literal,unsigned char *dst){
    unsigned i=p->code.count;
    if(i>=DEVIL_GL_OPS)return 0;
    p->code.ops[i]=(devil_gl_op){op,a,b,literal};
    p->code.count++;
    *dst=(unsigned char)i;
    return 1;
}
static int number(parser *p,value *v){
    const char *s=space(p->src);
    unsigned digits=0;
    float x=0,scale=1;
    while(*s>='0'&&*s<='9'){
        if(++digits>9)return 0;
        x=x*10+(*s++-'0');
    }
    if(*s!='.')return 0;
    s++;
    while(*s>='0'&&*s<='9'){
        if(++digits>16)return 0;
        scale*=10;
        x+=(*s++-'0')/scale;
    }
    if(!digits||ident(*s))return 0;
    p->src=s;
    v->n=1;
    return emit(p,'f',0,0,x,v->lane);
}
static int expr(parser *,value *,unsigned,unsigned);
static int atom(parser *p,value *v,unsigned depth){
    if(depth>24)return 0;
    if(take(p,"(")){
        if(!expr(p,v,0,depth+1)||!take(p,")"))return 0;
    }else if(take(p,"-")){
        if(!atom(p,v,depth+1))return 0;
        for(unsigned i=0;i<v->n;i++)
            if(!emit(p,'n',v->lane[i],0,0,&v->lane[i]))return 0;
    }else if(take(p,"gl_Color")){
        p->dynamic=1;
        v->n=4;
        for(unsigned i=0;i<4;i++)
            if(!emit(p,'c',i,0,0,&v->lane[i]))return 0;
    }else{
        unsigned size=take(p,"vec4")?4:take(p,"vec3")?3:take(p,"vec2")?2:0;
        if(!size){
            if(!number(p,v))return 0;
        }else{
            if(!take(p,"("))return 0;
            v->n=0;
            do{
                value part={0};
                if(!expr(p,&part,0,depth+1)||part.n>size-v->n)return 0;
                for(unsigned i=0;i<part.n;i++)v->lane[v->n++]=part.lane[i];
            }while(take(p,","));
            if(!take(p,")"))return 0;
            if(v->n==1)while(v->n<size){v->lane[v->n]=v->lane[0];v->n++;}
            if(v->n!=size)return 0;
        }
    }
    if(take(p,".")){
        const char *s=space(p->src);
        const char *set=(*s=='r'||*s=='g'||*s=='b'||*s=='a')?"rgba":"xyzw";
        value result={0};
        while(ident(*s)){
            unsigned j=0;
            while(j<v->n&&set[j]!=*s)j++;
            if(j==v->n||result.n==4)return 0;
            result.lane[result.n++]=v->lane[j];
            s++;
        }
        if(!result.n)return 0;
        *v=result;
        p->src=s;
    }
    return 1;
}
static int expr(parser *p,value *v,unsigned min,unsigned depth){
    if(!atom(p,v,depth))return 0;
    for(;;){
        const char *s=space(p->src);
        char op=*s;
        unsigned prec=(op=='+'||op=='-')?1:(op=='*'||op=='/')?2:0;
        if(!prec||prec<min)return 1;
        if((op=='+'||op=='-')&&s[1]==op)return 0;
        p->src=s+1;
        value rhs={0},result={0};
        if(!expr(p,&rhs,prec+1,depth+1))return 0;
        if(v->n!=rhs.n&&v->n!=1&&rhs.n!=1)return 0;
        result.n=v->n>rhs.n?v->n:rhs.n;
        for(unsigned i=0;i<result.n;i++)
            if(!emit(p,op,v->lane[v->n==1?0:i],rhs.lane[rhs.n==1?0:i],0,&result.lane[i]))return 0;
        *v=result;
    }
}
static uint32_t evaluate(const devil_gl_fragment *f,uint32_t rgb){
    if(f->constant)return f->rgb;
    if(!f->count)return rgb;
    if(f->count>DEVIL_GL_OPS)return 0;
    float reg[DEVIL_GL_OPS];
    for(unsigned i=0;i<f->count;i++){
        devil_gl_op op=f->ops[i];
        if(op.kind=='f')reg[i]=op.literal;
        else if(op.kind=='c'){
            if(op.a>3)return 0;
            reg[i]=op.a==3?1.0f:((rgb>>(16-8*op.a))&255)/255.0f;
        }else{
            if(op.a>=i||op.b>=i)return 0;
            float a=reg[op.a],b=reg[op.b];
            switch(op.kind){
                case 'n':reg[i]=-a;break;
                case '+':reg[i]=a+b;break;
                case '-':reg[i]=a-b;break;
                case '*':reg[i]=a*b;break;
                case '/':reg[i]=b==0?0:a/b;break;
                default:return 0;
            }
        }
    }
    unsigned out=0;
    for(unsigned i=0;i<3;i++){
        if(f->output[i]>=f->count)return 0;
        out=(out<<8)|channel(reg[f->output[i]]);
    }
    return out;
}
int devil_gl_compile_fragment(const char *s,devil_gl_fragment *out){
    if(!s||!out)return 0;
    parser p={.src=s};
    if(!take(&p,"void")||!take(&p,"main")||!take(&p,"("))return 0;
    (void)take(&p,"void");
    value result={0};
    if(!take(&p,")")||!take(&p,"{")||!take(&p,"gl_FragColor")||!take(&p,"=")||
       !expr(&p,&result,0,0)||result.n!=4||!take(&p,";")||!take(&p,"}")||*space(p.src))return 0;
    for(unsigned i=0;i<3;i++)p.code.output[i]=result.lane[i];
    if(!p.dynamic){
        p.code.rgb=evaluate(&p.code,0);
        p.code.constant=1;
    }
    *out=p.code;
    return 1;
}
