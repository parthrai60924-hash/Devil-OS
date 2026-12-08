#include "nvidia_falcon.h"
static int valid_io(const nvidia_falcon_io *io){return io&&io->read&&io->write&&io->delay;}
static int valid_image(const nvidia_falcon_image *i){
    if(!i||!i->code||!i->code_bytes||(i->code_bytes&3)||(i->code_offset&(NVIDIA_FALCON_IMEM_BLOCK-1)))return 0;
    if(i->code_offset>NVIDIA_FALCON_IMEM_MAX||i->code_bytes>NVIDIA_FALCON_IMEM_MAX-i->code_offset)return 0;
    if(i->data_bytes){
        if(!i->data||(i->data_bytes&3)||(i->data_offset&3))return 0;
        if(i->data_offset>NVIDIA_FALCON_DMEM_MAX||i->data_bytes>NVIDIA_FALCON_DMEM_MAX-i->data_offset)return 0;
    }
    if(i->boot_vector&3||!i->timeout_us||i->timeout_us>10000000u)return 0;
    return 1;
}
static uint32_t word(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void load_imem(const nvidia_falcon_io *io,const nvidia_falcon_image *i){
    /* Auto-increment write port; a tag is written at each 256-byte block. */
    io->write(io->ctx,NVIDIA_FALCON_IMEMC,i->code_offset|(1u<<24));
    for(size_t off=0;off<i->code_bytes;off+=4){
        if(!((i->code_offset+off)&(NVIDIA_FALCON_IMEM_BLOCK-1)))
            io->write(io->ctx,NVIDIA_FALCON_IMEMT,i->code_tag+(uint32_t)((off)/NVIDIA_FALCON_IMEM_BLOCK));
        io->write(io->ctx,NVIDIA_FALCON_IMEMD,word(i->code+off));
    }
}
static void load_dmem(const nvidia_falcon_io *io,const nvidia_falcon_image *i){
    io->write(io->ctx,NVIDIA_FALCON_DMEMC,i->data_offset|(1u<<24));
    for(size_t off=0;off<i->data_bytes;off+=4)io->write(io->ctx,NVIDIA_FALCON_DMEMD,word(i->data+off));
}
int nvidia_falcon_boot(const nvidia_falcon_io *io,const nvidia_falcon_image *img){
    if(!valid_io(io)||!valid_image(img))return 0;
    /* Refuse a processor that is already running; reset is the owner's job. */
    uint32_t ctl=io->read(io->ctx,NVIDIA_FALCON_CPUCTL);
    if(ctl==UINT32_MAX||!(ctl&NVIDIA_FALCON_CPUCTL_HALTED))return 0;
    load_imem(io,img);
    if(img->data_bytes)load_dmem(io,img);
    io->write(io->ctx,NVIDIA_FALCON_MAILBOX0,img->mailbox0_arg);
    io->write(io->ctx,NVIDIA_FALCON_MAILBOX1,img->mailbox1_arg);
    io->write(io->ctx,NVIDIA_FALCON_BOOTVEC,img->boot_vector);
    io->write(io->ctx,NVIDIA_FALCON_CPUCTL,NVIDIA_FALCON_CPUCTL_START);
    for(unsigned waited=0;waited<img->timeout_us;waited+=10){
        if(!io->delay(io->ctx,10))return 0;
        ctl=io->read(io->ctx,NVIDIA_FALCON_CPUCTL);
        if(ctl==UINT32_MAX)return 0;
        if((ctl&NVIDIA_FALCON_CPUCTL_HALTED)&&!(ctl&NVIDIA_FALCON_CPUCTL_START))
            return io->read(io->ctx,NVIDIA_FALCON_MAILBOX0)==0;
    }
    return 0;
}
int nvidia_falcon_boot_authenticated(const nvidia_falcon_io *io,const nvidia_falcon_image *img,
    const nvidia_fw_pin *code_pin,const nvidia_fw_pin *data_pin){
    if(!img||!code_pin||!nvidia_fw_authenticate(code_pin,img->code,img->code_bytes))return 0;
    if(img->data_bytes&&(!data_pin||!nvidia_fw_authenticate(data_pin,img->data,img->data_bytes)))return 0;
    return nvidia_falcon_boot(io,img);
}
