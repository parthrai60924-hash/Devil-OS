/* Experimental modern VirtIO PCI 2D scanout, synchronous control queue.
 * CPU desktop scanout plus optional experimental VirGL commands. */
#include <stdint.h>
#include "virtio_gpu.h"
#include "gpu3d.h"
#include "gpu3d_protocol.h"
#include "pci.h"
#include "memory.h"
#include "mmio.h"
#include "framebuffer.h"
#include "timer.h"
#include "serial.h"
typedef struct {uint64_t addr;uint32_t len;uint16_t flags,next;} descriptor;
static volatile uint8_t *common,*device_cfg;
static unsigned cap_count,cap_payload_size;
static uint8_t cap_payload[4096-24];
static volatile uint16_t *notify;
static volatile descriptor *desc;
static volatile uint16_t *avail,*used_idx;
static volatile uint32_t *used,*req,*rsp;
static uint64_t dma,pixels_phys;
static unsigned width,height;
static unsigned short last;
static uint32_t fence_id;
static unsigned response_bytes, virgl_capset, virgl_version;
static int virgl_caps_ready,virgl_shader_verified;
static int transport_ready,live,failed,shown,virgl,virgl_ready,virgl_pixels;
static int gpu3d_exchange_shared(const uint32_t *request,unsigned bytes);
static const pci_device_t *dev;
static void fence(void){__asm__ volatile("mfence":::"memory");}
static uint32_t r32(unsigned o){return *(volatile uint32_t *)(common+o);}
static uint16_t r16(unsigned o){return *(volatile uint16_t *)(common+o);}
static void w32(unsigned o,uint32_t v){*(volatile uint32_t *)(common+o)=v;}
static void w16(unsigned o,uint16_t v){*(volatile uint16_t *)(common+o)=v;}
static void w64(unsigned o,uint64_t v){w32(o,(uint32_t)v);w32(o+4,v>>32);}
static volatile uint8_t *map_cap(unsigned pos,unsigned min,unsigned *length){
    uint32_t b=pci_config_read32(dev,pos+4),offset=pci_config_read32(dev,pos+8),n=pci_config_read32(dev,pos+12);
    unsigned bar=b&255;
    if(bar>5||n<min||n>65536||offset>UINT32_MAX-n)return 0;
    uint64_t phys=pci_mmio_bar(dev,bar);
    if(!phys||phys>UINT64_MAX-offset)return 0;
    *length=n;return mmio_map_boot_window(phys+offset,n);
}
static int discover(void){
    unsigned notify_len=0,mult=0,common_len=0,device_len=0;
    volatile uint8_t *notify_base=0;
    if(!(pci_config_read32(dev,4)&0x00100000u))return 0;
    unsigned pos=pci_config_read32(dev,0x34)&0xfc;
    for(unsigned count=0;pos>=0x40&&pos<=0xfc&&count<48;count++){
        uint32_t h=pci_config_read32(dev,pos);
        unsigned next=(h>>8)&0xfc,len=(h>>16)&255,type=h>>24;
        if((h&255)==9&&len>=16&&pos+len<=256){
            if(type==1&&!common)common=map_cap(pos,56,&common_len);
            if(type==4&&!device_cfg)device_cfg=map_cap(pos,16,&device_len);
            if(type==2&&len>=20&&!notify_base){notify_base=map_cap(pos,2,&notify_len);mult=pci_config_read32(dev,pos+16);}
        }
        if(next==pos)break;
        pos=next;
    }
    if(!common||!notify_base)return 0;
    common[20]=0;
    unsigned spins=1000000;while(common[20]&&--spins)__asm__ volatile("pause");
    if(!spins)return 0;
    common[20]=1;common[20]=3;
    w32(0,1);if(!(r32(4)&1))return 0;
    w32(0,0);virgl=(r32(4)&1u)!=0;
    w32(8,0);w32(12,virgl?1u:0u);w32(8,1);w32(12,1);
    common[20]=11;if(!(common[20]&8))return 0;
    w16(22,0);unsigned q=r16(24);
    if(q<8||r16(28))return 0;
    uint64_t offset=(uint64_t)r16(30)*mult;
    if(offset+2>notify_len||(offset&1))return 0;
    notify=(volatile uint16_t *)(notify_base+offset);
    w16(24,8);w16(26,0xffff);
    return 1;
}
static void fail(void){
    failed=1;transport_ready=0;live=0;virgl_ready=0;virgl_pixels=0;gpu3d_protocol_bind(0);
    if(common)common[20]|=128;
    if(dev)pci_write_command(dev,pci_read_command(dev)&~4u);
    /* Retain all DMA pages: controller may still own them. */
}
static void gpu_hex(uint32_t x){
    static const char h[]="0123456789ABCDEF";
    for(unsigned i=0;i<8;i++)serial_write_char(h[(x>>(28-i*4))&15]);
}
static void gpu_error(const char *stage){
    serial_print("GPU3D: ");serial_print(stage);serial_print("\r\n");
}
static void prepare(unsigned type){
    for(unsigned i=0;i<1024;i++){req[i]=0;rsp[i]=0;}
    req[0]=type;req[1]=1;req[2]=++fence_id;
}
static int send(unsigned bytes,unsigned response){
    response_bytes=0;
    if(failed||bytes<24||bytes>4096)return 0;
    desc[0]=(descriptor){dma+4096,bytes,1,1};
    desc[1]=(descriptor){dma+8192,4096,2,0};
    unsigned short at=avail[1];avail[2+at%8]=0;
    fence();avail[1]=at+1;fence();*notify=0;
    uint64_t start=timer_get_ticks();
    for(unsigned i=0;i<10000000;i++){
        if(*used_idx!=(uint16_t)last){
            fence();unsigned id=used[2*(last%8)],len=used[2*(last%8)+1];last++;
            if(id==0&&len>=24&&len<=4096&&(rsp[1]&1)&&rsp[2]==req[2]&&rsp[3]==req[3]){
                if(rsp[0]==response){response_bytes=len;return 1;}
                /* A valid fenced protocol error is not a transport failure. */
                if(rsp[0]>=0x1200&&rsp[0]<=0x1205){
                    serial_print("GPU: fenced protocol error command=");gpu_hex(req[0]);
                    serial_print(" response=");gpu_hex(rsp[0]);serial_print("\r\n");return 0;
                }
            }
            gpu_error("invalid queue completion");fail();return 0;
        }
        if(timer_get_ticks()-start>=200)break;
        __asm__ volatile("pause");
    }
    gpu_error("control queue timed out");fail();return 0;
}
int virtio_gpu_active(void){return live;}
int virtio_gpu_present(void){
    if(!live)return 0;
    prepare(0x105);req[8]=width;req[9]=height;req[12]=1;
    if(!send(56,0x1100))return 0;
    prepare(0x104);req[8]=width;req[9]=height;req[10]=1;
    if(!send(48,0x1100))return 0;
    if(!shown){shown=1;serial_print("VIDEO: VirtIO GPU resource transfer and flush completed.\r\n");}
    return 1;
}
static int init_transport(void){
    if(transport_ready||failed)return transport_ready;
    for(unsigned i=0;i<pci_device_count();i++){const pci_device_t *d=pci_device_get(i);if(d->vendor_id==0x1af4&&d->device_id==0x1050){dev=d;break;}}
    if(!dev||!memory_get_hhdm_offset()){gpu_error("PCI device or direct map unavailable");return 0;}
    pci_write_command(dev,(pci_read_command(dev)|2u|0x400u)&~4u);
    if(!discover()){gpu_error("PCI capability or feature negotiation failed");fail();return 0;}
    dma=pmm_alloc_contiguous(3);if(!dma){gpu_error("control queue allocation failed");fail();return 0;}
    uint64_t h=memory_get_hhdm_offset();
    volatile uint8_t *page=(volatile uint8_t *)(h+dma);
    for(unsigned i=0;i<12288;i++)page[i]=0;
    desc=(volatile descriptor *)page;avail=(volatile uint16_t *)(page+128);
    used_idx=(volatile uint16_t *)(page+258);used=(volatile uint32_t *)(page+260);
    req=(volatile uint32_t *)(page+4096);rsp=(volatile uint32_t *)(page+8192);
    avail[0]=1;last=0;
    w64(32,dma);w64(40,dma+128);w64(48,dma+256);w16(28,1);
    pci_write_command(dev,pci_read_command(dev)|4u);common[20]=15;
    transport_ready=1;
    gpu_error(virgl?"control queue ready, VirGL offered":"control queue ready, VirGL unavailable");
    return 1;
}
int virtio_gpu_init(void){
    if(live||failed)return live;
    if(!init_transport())return 0;
    uint64_t h=memory_get_hhdm_offset();
    prepare(0x100);if(!send(24,0x1101))return 0;
    /* First scanout, fixed supported desktop size. */
    if(!rsp[10]){fail();return 0;}
    width=1280;height=720;
    if(rsp[8]<width||rsp[9]<height){width=800;height=600;}
    if(rsp[8]<width||rsp[9]<height){fail();return 0;}
    unsigned bytes=width*height*4,pages=(bytes+4095)/4096;
    pixels_phys=pmm_alloc_contiguous(pages);if(!pixels_phys){fail();return 0;}
    volatile uint32_t *pixels=(volatile uint32_t *)(h+pixels_phys);
    for(unsigned i=0;i<pages*1024;i++)pixels[i]=0;
    prepare(0x101);req[6]=1;req[7]=2;req[8]=width;req[9]=height;
    if(!send(40,0x1100))return 0; /* B8G8R8X8_UNORM */
    prepare(0x106);req[6]=1;req[7]=1;req[8]=(uint32_t)pixels_phys;req[9]=pixels_phys>>32;req[10]=bytes;
    if(!send(48,0x1100))return 0;
    prepare(0x103);req[8]=width;req[9]=height;req[10]=0;req[11]=1;
    if(!send(48,0x1100))return 0;
    if(!framebuffer_set_rgb32(pixels,width,height)){fail();return 0;}
    live=1;serial_print("VIDEO: VirtIO GPU 2D scanout ready.\r\n");return virtio_gpu_present();
}

/* The 2D and 3D protocols share one device and queue; no second PCI reset.
 * Boot/main-loop callers must serialize submissions. */
static int gpu3d_exchange_shared(const uint32_t *request,unsigned bytes){
    if(!transport_ready||!virgl||failed||!request||bytes<24||bytes>4096||(bytes&3))return 0;
    for(unsigned i=0;i<bytes/4;i++)req[i]=request[i];
    for(unsigned i=0;i<1024;i++)rsp[i]=0;
    /* Use the transport's unique fence sequence for both 2D and 3D. */
    req[2]=++fence_id;req[3]=0;
    return send(bytes,0x1100);
}
/* Offscreen render test. DMA page is retained if cleanup is uncertain.
 * The host must write two different exact colors, not just return OK. */
/* Query advertised capsets before submitting VirGL commands. A fixed
 * response page bounds the maximum capability payload we can consume. */
static int gpu3d_discover_caps(void){
    virgl_caps_ready=0;virgl_capset=0;virgl_version=0;cap_payload_size=0;
    if(!device_cfg)return 0;
    /* num_capsets is device configuration offset 12. Read a stable snapshot. */
    int stable=0;
    for(unsigned attempt=0;attempt<16;attempt++){
        uint8_t generation=common[21];
        fence();
        cap_count=*(volatile uint32_t *)(device_cfg+12);
        fence();
        if(generation==common[21]){stable=1;break;}
    }
    if(!stable||!cap_count||cap_count>64)return 0;
    for(unsigned index=0;index<cap_count;index++){
        prepare(0x108);req[6]=index;
        if(!send(32,0x1102)||response_bytes<40)return 0;
        unsigned id=rsp[6],version=rsp[7],size=rsp[8];
        if(!id)continue;
        /* Legacy VirGL contexts use capset 1, not Venus or other protocols. */
        if(id!=1||!version||!size||size>4096-24)continue;
        prepare(0x109);req[6]=id;req[7]=version;
        if(!send(32,0x1103)||response_bytes<24+size)return 0;
        for(unsigned i=0;i<size;i++)cap_payload[i]=((volatile uint8_t *)rsp)[24+i];
        cap_payload_size=size;
        virgl_capset=id;virgl_version=version;virgl_caps_ready=1;
        gpu_error("VirGL capability payload received");
        return 1;
    }
    return 0;
}
/* Copy the cached legacy VirGL capability payload to a caller-owned buffer.
 * A null buffer queries the required size. No partial copies. */
unsigned gpu3d_get_caps(uint32_t *id,uint32_t *version,void *buffer,unsigned capacity){
    if(!virgl_caps_ready||failed)return 0;
    if(id)*id=virgl_capset;
    if(version)*version=virgl_version;
    if(!buffer)return cap_payload_size;
    if(capacity<cap_payload_size)return 0;
    for(unsigned i=0;i<cap_payload_size;i++)((uint8_t *)buffer)[i]=cap_payload[i];
    return cap_payload_size;
}
/* Exercise host shader execution, not just successful command replies.
 * Run in a dedicated context; destroy it before releasing backing pages. */
static int gpu3d_shader_test(void){
    static const char vs[]="VERT\nDCL IN[0]\nDCL OUT[0], POSITION\nIMM[0] FLT32 {0.5, 0.0, 0.0, 0.0}\nADD OUT[0], IN[0], IMM[0]\nEND\n";
    static const char fs[]="FRAG\nDCL OUT[0], COLOR\nIMM[0] FLT32 {0.0, 0.5, 0.0, 0.5}\nADD OUT[0], IMM[0], IMM[0]\nEND\n";
    static const uint32_t positions[]={0xbf000000,0xbf000000,0,0x3f800000,0x3f000000,0xbf000000,0,0x3f800000,0,0x3f000000,0,0x3f800000};
    const unsigned ctx=3,rt=3,vb=4;
    uint64_t p=pmm_alloc_page(),q=pmm_alloc_page();
    if(!p||!q){if(p)pmm_free_page(p);if(q)pmm_free_page(q);return 0;}
    volatile uint32_t *pixels=(volatile uint32_t *)(memory_get_hhdm_offset()+p);
    volatile uint32_t *vertices=(volatile uint32_t *)(memory_get_hhdm_offset()+q);
    int context=0,r=0,b=0,ra=0,ba=0,ok=0,clean=1;
    for(unsigned i=0;i<256;i++)pixels[i]=0x12345678;
    for(unsigned i=0;i<12;i++)vertices[i]=positions[i];
    fence();
    if(!(context=gpu3d_context_create(ctx)))goto done;
    if(!(r=gpu3d_resource_create(rt,2,1,2,16,16,1,1)))goto done;
    if(!(b=gpu3d_buffer_create(vb,48,0)))goto done;
    if(!(ra=gpu3d_backing_attach(rt,p,1024)))goto done;
    if(!(ba=gpu3d_backing_attach(vb,q,48)))goto done;
    if(!gpu3d_resource_attach(ctx,rt)||!gpu3d_resource_attach(ctx,vb))goto done;
    if(!gpu3d_buffer_upload(ctx,vb,48,0,48)||!gpu3d_clear_rgba8(ctx,rt,20,9))goto done;
    if(!gpu3d_shader_create(ctx,21,0,vs,sizeof(vs),300)||!gpu3d_shader_create(ctx,22,1,fs,sizeof(fs),300))goto done;
    if(!gpu3d_shader_bind(ctx,21,0)||!gpu3d_shader_bind(ctx,22,1)||!gpu3d_triangle_state(ctx,30,vb)||!gpu3d_draw_triangle(ctx))goto done;
    if(!gpu3d_readback(ctx,rt,16,16))goto done;
    fence();
    /* The vertex shader translates the triangle right by four pixels.
     * The fragment shader computes green using ADD. Both stages must
     * affect the readback; a pass-through vertex shader cannot pass. */
    if(pixels[8*16+12]==0xff00ff00u&&pixels[8*16+8]==0xffff0000u&&
       pixels[0]==0xffff0000u&&pixels[255]==0xffff0000u)ok=1;
done:
    if(context&&!gpu3d_context_destroy(ctx))clean=0;
    if(ra&&!gpu3d_backing_detach(rt))clean=0;
    if(ba&&!gpu3d_backing_detach(vb))clean=0;
    if(r&&!gpu3d_resource_unref(rt))clean=0;
    if(b&&!gpu3d_resource_unref(vb))clean=0;
    if(clean&&!failed){pmm_free_page(p);pmm_free_page(q);}
    return ok&&clean&&!failed;
}
/* Indexed draw: four vertices, six 16-bit indices form two triangles. Both
 * triangles must cover pixels, so a broken index buffer, draw call or
 * vertex fetch cannot pass. Pixel checks only, no command acknowledgement. */
static int gpu3d_indexed_test(void){
    static const char vs[]="VERT\nDCL IN[0]\nDCL OUT[0], POSITION\nMOV OUT[0], IN[0]\nEND\n";
    static const char fs[]="FRAG\nDCL OUT[0], COLOR\nIMM[0] FLT32 {0.0, 0.5, 0.0, 0.5}\nADD OUT[0], IMM[0], IMM[0]\nEND\n";
    static const uint32_t positions[16]={
        0xbf000000,0xbf000000,0,0x3f800000, 0x3f000000,0xbf000000,0,0x3f800000,
        0xbf000000,0x3f000000,0,0x3f800000, 0x3f000000,0x3f000000,0,0x3f800000};
    const unsigned ctx=4,rt=5,vb=6,ib=7;
    uint64_t p=pmm_alloc_page(),q=pmm_alloc_page(),x=pmm_alloc_page();
    if(!p||!q||!x){if(p)pmm_free_page(p);if(q)pmm_free_page(q);if(x)pmm_free_page(x);return 0;}
    volatile uint32_t *pixels=(volatile uint32_t *)(memory_get_hhdm_offset()+p);
    volatile uint32_t *vertices=(volatile uint32_t *)(memory_get_hhdm_offset()+q);
    volatile uint16_t *indices=(volatile uint16_t *)(memory_get_hhdm_offset()+x);
    static const uint16_t idx[6]={0,1,2,2,1,3};
    int context=0,r=0,bv=0,bi=0,ra=0,va=0,ia=0,ok=0,clean=1;
    for(unsigned i=0;i<256;i++)pixels[i]=0x12345678;
    for(unsigned i=0;i<16;i++)vertices[i]=positions[i];
    for(unsigned i=0;i<6;i++)indices[i]=idx[i];
    fence();
    if(!(context=gpu3d_context_create(ctx)))goto done;
    if(!(r=gpu3d_resource_create(rt,2,1,2,16,16,1,1)))goto done;
    if(!(bv=gpu3d_buffer_create(vb,64,0)))goto done;
    if(!(bi=gpu3d_buffer_create(ib,12,1)))goto done;
    if(!(ra=gpu3d_backing_attach(rt,p,1024)))goto done;
    if(!(va=gpu3d_backing_attach(vb,q,64)))goto done;
    if(!(ia=gpu3d_backing_attach(ib,x,12)))goto done;
    if(!gpu3d_resource_attach(ctx,rt)||!gpu3d_resource_attach(ctx,vb)||!gpu3d_resource_attach(ctx,ib))goto done;
    if(!gpu3d_buffer_upload(ctx,vb,64,0,64)||!gpu3d_buffer_upload(ctx,ib,12,0,12))goto done;
    if(!gpu3d_clear_rgba8(ctx,rt,20,9))goto done;
    if(!gpu3d_shader_create(ctx,31,0,vs,sizeof(vs),300)||!gpu3d_shader_create(ctx,32,1,fs,sizeof(fs),300))goto done;
    if(!gpu3d_shader_bind(ctx,31,0)||!gpu3d_shader_bind(ctx,32,1)||!gpu3d_triangle_state(ctx,40,vb))goto done;
    if(!gpu3d_draw_indexed(ctx,ib,2,0,12,4,0,6))goto done;
    if(!gpu3d_readback(ctx,rt,16,16))goto done;
    fence();
    /* Quad spans pixels 4..11 on both axes; background is the clear color. */
    if(pixels[8*16+8]==0xff00ff00u&&pixels[6*16+6]==0xff00ff00u&&
       pixels[10*16+10]==0xff00ff00u&&pixels[10*16+6]==0xff00ff00u&&
       pixels[6*16+10]==0xff00ff00u&&
       pixels[0]==0xffff0000u&&pixels[255]==0xffff0000u&&
       pixels[8*16+2]==0xffff0000u&&pixels[2*16+8]==0xffff0000u&&
       pixels[8*16+13]==0xffff0000u&&pixels[13*16+8]==0xffff0000u)ok=1;
done:
    if(context&&!gpu3d_context_destroy(ctx))clean=0;
    if(ra&&!gpu3d_backing_detach(rt))clean=0;
    if(va&&!gpu3d_backing_detach(vb))clean=0;
    if(ia&&!gpu3d_backing_detach(ib))clean=0;
    if(r&&!gpu3d_resource_unref(rt))clean=0;
    if(bv&&!gpu3d_resource_unref(vb))clean=0;
    if(bi&&!gpu3d_resource_unref(ib))clean=0;
    if(clean&&!failed){pmm_free_page(p);pmm_free_page(q);pmm_free_page(x);}
    return ok&&clean&&!failed;
}
/* Texture sampling: a 2x2 BGRA8 texture with four distinct texels is mapped
 * onto a quad (two triangles, six vertices with position and UV). The shader
 * output comes only from TEX, so the four quadrant pixels must show the four
 * texels in a consistent orientation; a missing sampler, texture upload or
 * UV interpolation cannot pass. */
static void hex8(uint32_t v){
    static const char d[]="0123456789abcdef";char t[9];
    for(unsigned i=0;i<8;i++)t[i]=d[(v>>(28-4*i))&15u];t[8]=0;serial_print(t);
}
static void tex_fail(unsigned step){
    serial_print("GPU3D: texture step ");hex8(step);serial_print(" failed\r\n");
}
static int gpu3d_texture_test(void){
    static const char vs[]="VERT\nDCL IN[0]\nDCL IN[1]\nDCL OUT[0], POSITION\nDCL OUT[1], GENERIC[0]\nMOV OUT[0], IN[0]\nMOV OUT[1], IN[1]\nEND\n";
    static const char fs[]="FRAG\nDCL IN[0], GENERIC[0], PERSPECTIVE\nDCL OUT[0], COLOR\nDCL SAMP[0]\nDCL SVIEW[0], 2D, FLOAT\nTEX OUT[0], IN[0], SAMP[0], 2D\nEND\n";
    enum { H=0x3f800000u, P=0x3f000000u, N=0xbf000000u };
    static const uint32_t vert[48]={
        N,N,0,H, 0,0,0,H,   P,N,0,H, H,0,0,H,   N,P,0,H, 0,H,0,H,
        N,P,0,H, 0,H,0,H,   P,N,0,H, H,0,0,H,   P,P,0,H, H,H,0,H};
    static const uint32_t texels[4]={0xff0000ffu,0xff00ff00u,0xffffff00u,0xffffffffu}; /* t00 t10 t01 t11 */
    const unsigned ctx=5,rt=8,vb=9,tex=10;
    uint64_t p=pmm_alloc_page(),q=pmm_alloc_page(),x=pmm_alloc_page();
    if(!p||!q||!x){if(p)pmm_free_page(p);if(q)pmm_free_page(q);if(x)pmm_free_page(x);return 0;}
    volatile uint32_t *pixels=(volatile uint32_t *)(memory_get_hhdm_offset()+p);
    volatile uint32_t *vertices=(volatile uint32_t *)(memory_get_hhdm_offset()+q);
    volatile uint32_t *tx=(volatile uint32_t *)(memory_get_hhdm_offset()+x);
    int context=0,r=0,bv=0,bt=0,ra=0,va=0,ta=0,ok=0,clean=1,sampler=0;
    for(unsigned i=0;i<256;i++)pixels[i]=0x12345678;
    for(unsigned i=0;i<48;i++)vertices[i]=vert[i];
    for(unsigned i=0;i<4;i++)tx[i]=texels[i];
    fence();
    static const uint32_t blend[10]={0,0,0x78000000u,0,0,0,0,0,0,0};
    static const uint32_t raster[8]={0x60000002u,0x3f800000u,0,0,0x3f800000u,0,0,0};
    static const uint32_t dsa[4]={0,0,0,0};
    static const uint32_t ve[8]={0,0,0,31, 16,0,0,31};
    static const uint32_t scale[3]={0x41000000u,0x41000000u,0x3f000000u};
    if(!(context=gpu3d_context_create(ctx))){tex_fail(1);goto done;}
    if(!(r=gpu3d_resource_create(rt,2,1,2,16,16,1,1))){tex_fail(2);goto done;}
    if(!(bv=gpu3d_buffer_create(vb,192,0))){tex_fail(3);goto done;}
    if(!(bt=gpu3d_texture_create(tex,2,2))){tex_fail(4);goto done;}
    if(!(ra=gpu3d_backing_attach(rt,p,1024))){tex_fail(5);goto done;}
    if(!(va=gpu3d_backing_attach(vb,q,192))){tex_fail(6);goto done;}
    if(!(ta=gpu3d_backing_attach(tex,x,16))){tex_fail(7);goto done;}
    if(!gpu3d_resource_attach(ctx,rt)||!gpu3d_resource_attach(ctx,vb)||!gpu3d_resource_attach(ctx,tex)){tex_fail(8);goto done;}
    if(!gpu3d_buffer_upload(ctx,vb,192,0,192)||!gpu3d_texture_upload(ctx,tex,2,2,16)){tex_fail(9);goto done;}
    if(!gpu3d_clear_rgba8(ctx,rt,20,9)){tex_fail(10);goto done;}
    if(!gpu3d_shader_create(ctx,33,0,vs,sizeof(vs),300)||!gpu3d_shader_create(ctx,34,1,fs,sizeof(fs),300)){tex_fail(11);goto done;}
    if(!gpu3d_shader_bind(ctx,33,0)||!gpu3d_shader_bind(ctx,34,1)){tex_fail(12);goto done;}
    if(!gpu3d_state_create(ctx,GPU3D_STATE_BLEND,60,blend,10)||!gpu3d_state_create(ctx,GPU3D_STATE_RASTERIZER,61,raster,8)||
       !gpu3d_state_create(ctx,GPU3D_STATE_DEPTH_STENCIL_ALPHA,62,dsa,4)||!gpu3d_state_create(ctx,GPU3D_STATE_VERTEX_ELEMENTS,63,ve,8))goto done;
    if(!gpu3d_state_bind(ctx,GPU3D_STATE_BLEND,60)||!gpu3d_state_bind(ctx,GPU3D_STATE_RASTERIZER,61)||
       !gpu3d_state_bind(ctx,GPU3D_STATE_DEPTH_STENCIL_ALPHA,62)||!gpu3d_state_bind(ctx,GPU3D_STATE_VERTEX_ELEMENTS,63))goto done;
    if(!gpu3d_viewport_set(ctx,scale,scale)||!gpu3d_vertex_bind(ctx,vb,32,0)){tex_fail(13);goto done;}
    if(!gpu3d_sampler_view_create(ctx,50,tex)||!gpu3d_sampler_create(ctx,51,0)){tex_fail(14);goto done;}
    sampler=1;
    if(!gpu3d_sampler_bind(ctx,50,51)||!gpu3d_draw_arrays(ctx,4,0,6)){tex_fail(15);goto done;}
    if(!gpu3d_readback(ctx,rt,16,16)){tex_fail(16);goto done;}
    fence();
    {
        uint32_t a=pixels[6*16+6],b=pixels[6*16+10],c=pixels[10*16+6],d=pixels[10*16+10]; /* y*16+x */
        /* Orientation-agnostic: left column holds t00/t01 and right t10/t11,
         * consistently flipped or not. Background stays the clear color. */
        int upright=(a==texels[0]&&b==texels[1]&&c==texels[2]&&d==texels[3]);
        int flipped=(a==texels[2]&&b==texels[3]&&c==texels[0]&&d==texels[1]);
        if(!(upright||flipped)){
            serial_print("GPU3D: texture pixels ");hex8(a);serial_print(" ");hex8(b);serial_print(" ");hex8(c);serial_print(" ");hex8(d);serial_print(" bg ");hex8(pixels[0]);serial_print("\r\n");
        }
        if((upright||flipped)&&pixels[0]==0xffff0000u&&pixels[255]==0xffff0000u&&
           pixels[8*16+2]==0xffff0000u&&pixels[8*16+13]==0xffff0000u)ok=1;
    }
done:
    if(sampler&&!gpu3d_sampler_bind(ctx,0,0))clean=0;
    if(sampler&&!gpu3d_sampler_destroy(ctx,50,51))clean=0;
    if(context&&!gpu3d_context_destroy(ctx))clean=0;
    if(ra&&!gpu3d_backing_detach(rt))clean=0;
    if(va&&!gpu3d_backing_detach(vb))clean=0;
    if(ta&&!gpu3d_backing_detach(tex))clean=0;
    if(r&&!gpu3d_resource_unref(rt))clean=0;
    if(bv&&!gpu3d_resource_unref(vb))clean=0;
    if(bt&&!gpu3d_resource_unref(tex))clean=0;
    if(clean&&!failed){pmm_free_page(p);pmm_free_page(q);pmm_free_page(x);}
    return ok&&clean&&!failed;
}
static int gpu3d_pixel_test(void){
    const unsigned ctx=1,id=2,w=16,h=16,bytes=w*h*4;
    uint64_t phys=pmm_alloc_page();if(!phys)return 0;
    volatile uint32_t *data=(volatile uint32_t *)(memory_get_hhdm_offset()+phys);
    int context=0,resource=0,backing=0,attached=0,ok=0,clean=1;
    if(!(context=gpu3d_context_create(ctx))){gpu_error("context create failed");goto end;}
    if(!(resource=gpu3d_resource_create(id,2,1,2,w,h,1,1))){gpu_error("render resource create failed");goto end;}
    if(!(backing=gpu3d_backing_attach(id,phys,bytes))){gpu_error("backing attach failed");goto end;}
    if(!(attached=gpu3d_resource_attach(ctx,id))){gpu_error("context resource attach failed");goto end;}
    for(unsigned pass=0;pass<2;pass++){
        for(unsigned i=0;i<w*h;i++)data[i]=0x12345678;
        fence();
        /* A fresh surface for the second command avoids object replacement. */
        if(!gpu3d_clear_rgba8(ctx,id,10+pass,pass?10:9)){gpu_error("clear submission failed");goto end;}
        if(!gpu3d_readback(ctx,id,w,h)){gpu_error("pixel transfer failed");goto end;}
        fence();
        uint32_t expected=pass?0xff00ff00u:0xffff0000u;
        for(unsigned i=0;i<w*h;i++)if(data[i]!=expected){
            serial_print("GPU3D: pixel mismatch expected=");gpu_hex(expected);
            serial_print(" actual=");gpu_hex(data[i]);serial_print("\r\n");goto end;
        }
    }
    ok=1;
end:
    if(attached&&!gpu3d_resource_detach(ctx,id))clean=0;
    if(context&&!gpu3d_context_destroy(ctx))clean=0;
    if(backing&&!gpu3d_backing_detach(id))clean=0;
    if(resource&&!gpu3d_resource_unref(id))clean=0;
    if(clean&&!failed)pmm_free_page(phys);
    return ok&&clean&&!failed;
}
int gpu3d_init(void){
    if(virgl_ready)return 1;
    if(!init_transport()||!virgl||failed)return 0;
    /* Preserve the previously working legacy clear path if discovery fails. */
    if(!gpu3d_discover_caps())gpu_error("VirGL capability discovery unavailable");
    if(failed)return 0;
    gpu3d_protocol_bind(gpu3d_exchange_shared);
    if(!gpu3d_pixel_test()){
        gpu3d_protocol_bind(0);return 0;
    }
    virgl_shader_verified=gpu3d_shader_test();
    if(virgl_shader_verified)gpu_error("VirGL shader triangle pixels verified");
    else gpu_error("VirGL shader triangle verification failed");
    if(!failed){
        if(gpu3d_indexed_test())gpu_error("VirGL indexed draw pixels verified");
        else gpu_error("VirGL indexed draw verification failed");
    }
    if(!failed){
        if(gpu3d_texture_test())gpu_error("VirGL textured draw pixels verified");
        else gpu_error("VirGL textured draw verification failed");
    }
    if(failed)return 0;
    virgl_ready=1;virgl_pixels=1;serial_print("GPU3D: VirGL render-target clear and pixel readback verified.\r\n");return 1;
}
const char *gpu3d_status(void){
    if(failed)return "GPU transport failed";
    if(virgl_ready&&virgl_shader_verified)return "VirGL shader triangle readback verified";
    if(virgl_ready&&virgl_pixels)return virgl_caps_ready&&virgl_capset&&virgl_version?"VirGL caps received; clear/readback verified; shaders unverified":"VirGL clear/readback verified; caps or shaders unverified";
    return virgl?"VirGL offered; context unverified":"VirGL unavailable";
}
