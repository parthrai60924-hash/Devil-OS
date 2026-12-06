#include <assert.h>
#include <string.h>
#include "gfx_api.h"
#include "gpu_inventory.h"
int main(void){
    uint32_t a[256],b[256],za[256],zb[256];
    soft3d_target t={a,za,16,16,256},u={b,zb,16,16,256};
    gfx_immediate im={0};gfx_list list={0};
    soft3d_vertex v[]={{1,1,1,0,0,0xff0000},{12,1,1,0,0,0xff0000},{1,12,1,0,0,0xff0000}};
    assert(soft3d_clear(&t,0x123456)&&gfx_begin(&im,&t,0)&&!gfx_begin(&im,&t,0));
    for(unsigned i=0;i<3;i++)assert(gfx_vertex(&im,v+i));
    assert(gfx_end(&im)&&!gfx_end(&im)&&a[2*16+2]==0xff0000);
    assert(!gfx_list_execute(&list,&u)&&gfx_list_begin(&list)&&gfx_list_clear(&list,0x123456));
    assert(!gfx_list_triangles(&list,0,v,2)&&gfx_list_triangles(&list,0,v,3)&&gfx_list_end(&list));
    v[0].rgb=0;assert(gfx_list_execute(&list,&u)&&!memcmp(a,b,sizeof a)&&!memcmp(za,zb,sizeof za));
    assert(!gfx_list_clear(&list,0)&&gfx_list_begin(&list));
    for(unsigned i=0;i<GFX_MAX_COMMANDS;i++)assert(gfx_list_clear(&list,i));
    assert(!gfx_list_clear(&list,0)&&gfx_list_end(&list));
    pci_device_t d={0};d.class_code=3;d.vendor_id=0x8086;assert(gpu_classify(&d)==GPU_INTEL);
    d.vendor_id=0x1002;assert(gpu_classify(&d)==GPU_AMD);
    d.vendor_id=0x10de;assert(gpu_classify(&d)==GPU_NVIDIA);
    d.vendor_id=0x1af4;assert(gpu_classify(&d)==GPU_VIRTIO);
    d.class_code=2;assert(gpu_classify(&d)==GPU_NONE&&!gpu_classify(0));
    return 0;
}
