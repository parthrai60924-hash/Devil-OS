#include "gpu_mm.h"
/* Do not confuse a negative hardware status with successful completion. */
static int completed(struct gpu_mm *m,int rc){
 if(rc<0||rc>1)m->faulted=1;
 return rc==1;
}
int gpu_mm_faulted(const struct gpu_mm *m){return m&&m->faulted;}
static struct gpu_mm_object *obj(struct gpu_mm *m,unsigned id){
 return m&&!m->faulted&&id&&id<=GPU_MM_SLOTS&&m->objects[id-1].live?&m->objects[id-1]:0;
}
int gpu_mm_init(struct gpu_mm *m,uint64_t size,const struct gpu_mm_ops *ops,void *cookie){
 if(!m||!ops||!ops->map||!ops->unmap||!ops->save||!ops->load||!ops->run||!size||(size&4095))return 0;
 *m=(struct gpu_mm){0};m->ops=*ops;m->cookie=cookie;m->size=size;return 1;
}
unsigned gpu_mm_alloc(struct gpu_mm *m,uint32_t ctx,uint64_t va,uint64_t size){
 if(!m||m->faulted||!ctx||!size||(size&4095)||(va&4095)||size>m->size||va>UINT64_MAX-size)return 0;
 unsigned slot=GPU_MM_SLOTS;
 for(unsigned i=0;i<GPU_MM_SLOTS;i++){struct gpu_mm_object *o=&m->objects[i];
 if(!o->live){if(slot==GPU_MM_SLOTS)slot=i;continue;}
 if(o->ctx==ctx&&va<o->va+o->size&&o->va<va+size)return 0;}
 if(slot==GPU_MM_SLOTS)return 0;
 m->objects[slot]=(struct gpu_mm_object){.ctx=ctx,.va=va,.size=size,.live=1};return slot+1;
}
static int gap(struct gpu_mm *m,uint64_t size,uint64_t *out){
 uint64_t p=0;
 while(p<=m->size-size){uint64_t next=p;
 for(unsigned i=0;i<GPU_MM_SLOTS;i++){struct gpu_mm_object *o=&m->objects[i];
 if(o->resident&&p<o->offset+o->size&&o->offset<p+size&&o->offset+o->size>next)next=o->offset+o->size;}
 if(next==p){*out=p;return 1;}p=next;}
 return 0;
}
static int evict(struct gpu_mm *m){
 struct gpu_mm_object *v=0;
 for(unsigned i=0;i<GPU_MM_SLOTS;i++){struct gpu_mm_object *o=&m->objects[i];/* Queue references prevent destruction, not eviction. The serialized,
 * synchronous backend has no executing job during residency changes. */
 if(o->resident&&(!v||o->age<v->age))v=o;}
 if(!v)return 0;
 if(!completed(m,m->ops.save(m->cookie,v->ctx,v->va,v->offset,v->size)))return 0;
 if(!completed(m,m->ops.unmap(m->cookie,v->ctx,v->va,v->size)))return 0;
 v->resident=0;v->saved=1;return 1;
}
int gpu_mm_resident(struct gpu_mm *m,unsigned id){
 struct gpu_mm_object *o=obj(m,id);uint64_t p;
 if(!o||m->clock==UINT64_MAX)return 0;
 if(o->resident){o->age=++m->clock;return 1;}
 while(!gap(m,o->size,&p))if(!evict(m))return 0;
 /* load must zero fresh allocations or restore saved contents before mapping. */
 if(!completed(m,m->ops.load(m->cookie,o->ctx,o->va,p,o->size)))return 0;
 if(!completed(m,m->ops.map(m->cookie,o->ctx,o->va,p,o->size)))return 0;
 o->offset=p;o->resident=1;o->age=++m->clock;return 1;
}
int gpu_mm_free(struct gpu_mm *m,unsigned id){
 struct gpu_mm_object *o=obj(m,id);if(!o||o->pins)return 0;
 if(o->resident&&!completed(m,m->ops.unmap(m->cookie,o->ctx,o->va,o->size)))return 0;
 *o=(struct gpu_mm_object){0};return 1;
}
int gpu_mm_submit(struct gpu_mm *m,unsigned q,uint32_t ctx,unsigned id,unsigned priority,const uint32_t *words,unsigned n){
 struct gpu_mm_object *o=obj(m,id);
 if(!o||o->ctx!=ctx||q>=GPU_MM_QUEUES||priority>3||!words||!n||n>64||m->clock==UINT64_MAX)return 0;
 struct gpu_mm_queue *a=&m->queues[q];if(a->count==GPU_MM_DEPTH)return 0;
 struct gpu_mm_job *j=&a->jobs[a->count++];j->ctx=ctx;j->object=id;j->priority=priority;j->count=n;j->seq=++m->clock;
 for(unsigned i=0;i<n;i++)j->words[i]=words[i];
 o->pins++;return 1;
}
int gpu_mm_step(struct gpu_mm *m){
 if(!m||m->faulted)return -1;
 struct gpu_mm_queue *q=0;struct gpu_mm_job *j=0;
 /* FIFO per queue; priority across queue heads with bounded aging. */
 unsigned best=0;
 for(unsigned i=0;i<GPU_MM_QUEUES;i++){struct gpu_mm_queue *a=&m->queues[i];if(!a->count)continue;
 struct gpu_mm_job *b=&a->jobs[0];uint64_t age=(m->clock-b->seq)/8;
 unsigned score=age>=3?3:b->priority+(unsigned)age;if(score>3)score=3;
 if(!j||score>best||(score==best&&b->seq<j->seq)){q=a;j=b;best=score;}}
 if(!j)return 0;
 if(!gpu_mm_resident(m,j->object))return -1;
 /* Failed backend run retains job and pin; caller must recover backend before retry. */
 if(!completed(m,m->ops.run(m->cookie,j->ctx,j->words,j->count)))return -1;
 obj(m,j->object)->pins--;
 for(unsigned i=1;i<q->count;i++)q->jobs[i-1]=q->jobs[i];
 q->count--;return 1;
}
