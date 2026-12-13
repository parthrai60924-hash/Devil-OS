/* SPIR-V 1.0 fragment main: layout(location=0) outColor=inColor.bgra.
 * The host test also validates this embedded boot module with spirv-val. */
static const uint32_t sp_demo[]={
 0x07230203,0x10000,0,13,0,
 0x20011,1,0x3000e,0,1,
 0x7000f,4,9,0x6e69616d,0,7,8,0x30010,9,7,
 0x40047,7,30,0,0x40047,8,30,0,
 0x20013,1,0x30021,2,1,0x30016,3,32,0x40017,4,3,4,
 0x40020,5,1,4,0x40020,6,3,4,
 0x4003b,5,7,1,0x4003b,6,8,3,
 0x50036,1,9,0,2,0x200f8,10,
 0x4003d,4,11,7,0x9004f,4,12,11,11,2,1,0,3,
 0x3003e,8,12,0x100fd,0x10038
};
