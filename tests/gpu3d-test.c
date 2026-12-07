#include "gpu3d.h"
#include "gpu3d_protocol.h"
#include <assert.h>
#include <stdio.h>
static uint32_t expected_type, expected_ctx, expected_size, seen;
static int reply=1;
static int mock(const uint32_t *p,unsigned size){
    assert(p[0]==expected_type);assert(p[4]==expected_ctx);assert(size==expected_size);
    assert(p[1]==1);assert(p[2]==++seen);assert(p[3]==0);assert(p[5]==0);
    switch(p[0]){
        case 0x200: assert(p[6]==5&&p[7]==0&&p[8]==0x69766564&&p[9]==0x6c);break;
        case 0x204: if(p[7]==0){assert(p[6]==9&&p[8]==64&&(p[9]==16||p[9]==32)&&p[10]==128&&p[11]==1&&p[12]==1&&p[13]==1);break;} assert(p[6]==9&&p[7]==2&&p[8]==1&&p[9]==8&&p[10]==640&&p[11]==480&&p[12]==1&&p[13]==1&&p[17]==0);break;
        case 0x202: case 0x203: case 0x102: assert(p[6]==9&&p[7]==0);break;
        case 0x106: assert(p[6]==9&&p[7]==1&&p[8]==0x1000&&p[9]==1&&p[10]==1024&&p[11]==0);break;
        case 0x107: assert(p[6]==9&&p[7]==0);break;
        case 0x205: assert(p[6]==16&&p[9]==32&&p[10]==1&&p[11]==1&&p[12]==16&&p[14]==9);break;
        case 0x206: assert(p[9]==16&&p[10]==16&&p[11]==1&&p[14]==9&&p[16]==64&&p[17]==1024);break;
        case 0x207:
            if(p[8]==0x70401){assert(size==64&&p[9]==11&&p[10]==0&&p[11]==8&&p[12]==300&&p[13]==0&&p[14]==0x54524556&&p[15]==0x00444e45);}
            else if(p[8]==0x2001f){assert(size==44&&p[10]==0&&(p[9]==11||p[9]==0));}
            else if(p[8]==0x10403){assert(size==40&&p[9]==11);}
            else if(p[8]==0x6000c){assert(size==60&&p[9]==1&&p[10]==0&&p[11]==1&&p[14]==4);}
            else if(size==48){assert(p[6]==16);if(p[8]==0x30006)assert(p[9]==16&&p[10]==0&&p[11]==9);else assert(p[8]==0x3000b&&p[9]==9&&p[10]==2&&p[11]==0);}
            else if(size==40){assert(p[8]==0x1000b&&p[9]==0);}
            else if(size==44){assert(p[6]==12&&p[7]==0&&p[8]==1&&p[9]==2&&p[10]==3);}
            else{assert(size==108&&p[6]==76&&p[8]==0x50801&&p[9]==10&&p[10]==9&&p[11]==1&&p[14]==0x30005&&p[18]==0x80007&&p[19]==4&&p[20]==0x3f800000&&p[21]==0&&p[22]==0&&p[23]==0x3f800000);}
            break;
    }
    return reply;
}
static void expect(uint32_t type,uint32_t ctx,uint32_t size){expected_type=type;expected_ctx=ctx;expected_size=size;}
int main(void){
    uint32_t words[]={1,2,3};
    assert(!gpu3d_context_create(1));
    gpu3d_protocol_bind(mock);
    assert(!gpu3d_context_create(0));assert(!gpu3d_submit(1,words,1001));assert(!gpu3d_submit(1,0,3));
    expect(0x200,1,96);assert(gpu3d_context_create(1));
    expect(0x204,0,72);assert(gpu3d_resource_create(9,2,1,8,640,480,1,1));
    expect(0x202,1,32);assert(gpu3d_resource_attach(1,9));
    expect(0x207,1,44);assert(gpu3d_submit(1,words,3));
    expect(0x106,0,48);assert(gpu3d_backing_attach(9,UINT64_C(0x100001000),1024));
    expect(0x207,1,108);assert(gpu3d_clear_rgba8(1,9,10,9));
    expect(0x206,1,72);assert(gpu3d_readback(1,9,16,16));
    assert(!gpu3d_readback(1,9,1024,2)&&!gpu3d_backing_attach(9,1,1024));
    expect(0x107,0,32);assert(gpu3d_backing_detach(9));
    expect(0x203,1,32);assert(gpu3d_resource_detach(1,9));
    expect(0x102,0,32);assert(gpu3d_resource_unref(9));
    expect(0x201,1,24);assert(gpu3d_context_destroy(1));
    expect(0x204,0,72);assert(gpu3d_buffer_create(9,128,0));assert(gpu3d_buffer_create(9,128,1));
    expect(0x205,1,72);assert(gpu3d_buffer_upload(1,9,128,16,32));
    assert(!gpu3d_buffer_upload(1,9,128,120,16));
    expect(0x207,1,48);assert(gpu3d_vertex_bind(1,9,16,0));assert(gpu3d_index_bind(1,9,2,0));
    assert(!gpu3d_index_bind(1,9,3,0));assert(!gpu3d_index_bind(1,9,2,1));
    expect(0x207,1,40);assert(gpu3d_index_bind(1,0,0,0));
    expect(0x207,1,64);assert(gpu3d_shader_create(1,11,0,"VERTEND",8,300));
    assert(!gpu3d_shader_create(1,11,2,"VERTEND",8,300));
    assert(!gpu3d_shader_create(1,11,0,"VERTEND",7,300));
    expect(0x207,1,44);assert(gpu3d_shader_bind(1,11,0));assert(gpu3d_shader_bind(1,0,0));
    uint32_t constants[]={1,2,3,4};
    expect(0x207,1,60);assert(gpu3d_shader_constants(1,1,0,constants,4));
    assert(!gpu3d_shader_constants(1,1,0,constants,3));
    expect(0x207,1,40);assert(gpu3d_shader_destroy(1,11));
    reply=0;expect(0x200,2,96);assert(!gpu3d_context_create(2));
    gpu3d_protocol_bind(0);assert(!gpu3d_submit(1,words,3));
    puts("GPU3D protocol tests passed (mock transport; no GPU execution)");
}
