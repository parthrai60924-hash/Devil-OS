#include "usb_boot_input.h"
static int contains(const uint8_t *a, uint8_t k) {
    for (unsigned i=0;i<6;i++) if (a[i]==k) return 1;
    return 0;
}
static int earlier(const uint8_t *a, unsigned i) {
    for (unsigned j=0;j<i;j++) if (a[j]==a[i]) return 1;
    return 0;
}
void usb_boot_keyboard_reset(usb_boot_keyboard_t *s, usb_boot_key_fn emit, void *ctx) {
    if (!s) return;
    const uint8_t empty[8]={0};
    usb_boot_keyboard_report(s,empty,8,emit,ctx);
}
int usb_boot_keyboard_report(usb_boot_keyboard_t *s,const uint8_t *r,size_t n,usb_boot_key_fn emit,void *ctx) {
    if (!s || !r || n!=8 || !emit) return 0;
    for (unsigned i=2;i<8;i++) if (r[i]>=1 && r[i]<=3) return 0;
    for (unsigned i=0;i<6;i++)
        if (s->keys[i] && !earlier(s->keys,i) && !contains(r+2,s->keys[i]))
            emit(ctx,s->keys[i],0);
    for (unsigned i=0;i<8;i++)
        if ((s->modifiers^r[0])&(1u<<i)) emit(ctx,(uint8_t)(0xe0+i),(r[0]>>i)&1);
    for (unsigned i=0;i<6;i++)
        if (r[i+2] && !earlier(r+2,i) && !contains(s->keys,r[i+2]))
            emit(ctx,r[i+2],1);
    s->modifiers=r[0];
    for (unsigned i=0;i<6;i++) s->keys[i]=r[i+2];
    return 1;
}
static int signed_byte(uint8_t x) { return x<128 ? x : (int)x-256; }
int usb_boot_mouse_report(const uint8_t *r,size_t n,usb_boot_mouse_fn emit,void *ctx) {
    if (!r || n<3 || !emit) return 0;
    emit(ctx,signed_byte(r[1]),signed_byte(r[2]),r[0]&7);
    return 1;
}
