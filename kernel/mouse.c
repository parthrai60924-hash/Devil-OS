#include <stdint.h>
#include "mouse.h"
#include "touchpad.h"
#include "timer.h"
#include "serial.h"
#include "usb_desktop_input.h"

static int mouse_x = 400;
static int mouse_y = 300;
static int screen_w = 800;
static int screen_h = 600;

static uint8_t buttons = 0;
static uint8_t packet[3];
static int packet_index = 0;
static int touchpad_requested,touchpad_active;
static touchpad_state tp;
static uint64_t tp_last;
void mouse_enable_touchpad_test(void){touchpad_requested=1;}

static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1, %0"
                      : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1"
                      : : "a"(value), "Nd"(port));
}

static int wait_input_empty(void)
{
    for (int i = 0; i < 100000; i++) {
        if (!(inb(0x64) & 0x02))
            return 1;
    }
    return 0;
}

static int wait_output_full(void)
{
    for (int i = 0; i < 100000; i++) {
        if (inb(0x64) & 0x01)
            return 1;
    }
    return 0;
}

static int controller_command(uint8_t command)
{
    if (!wait_input_empty())
        return 0;

    outb(0x64, command);
    return 1;
}

static int controller_read(uint8_t *value)
{
    if (!wait_output_full())
        return 0;

    *value = inb(0x60);
    return 1;
}

/* Wait specifically for a response from the auxiliary PS/2 port. */
static int wait_mouse_response(uint8_t *response)
{
    for (int i = 0; i < 100000; i++) {
        uint8_t status = inb(0x64);

        if (!(status & 0x01))
            continue;

        uint8_t value = inb(0x60);

        if (status & 0x20) {
            *response = value;
            return 1;
        }
    }

    return 0;
}

static int mouse_write(uint8_t value)
{
    if (!controller_command(0xD4))
        return 0;

    if (!wait_input_empty())
        return 0;

    outb(0x60, value);

    uint8_t response;

    if (!wait_mouse_response(&response))
        return 0;

    return response == 0xFA;
}

static int syn_arg(uint8_t v){
    if(!mouse_write(0xe6))return 0;
    for(int i=6;i>=0;i-=2)if(!mouse_write(0xe8)||!mouse_write((v>>i)&3))return 0;
    return 1;
}
static int syn_query(uint8_t q,uint8_t out[3]){
    if(!syn_arg(q)||!mouse_write(0xe9))return 0;
    for(unsigned i=0;i<3;i++)if(!wait_mouse_response(out+i))return 0;
    return 1;
}
static int syn_start(void){
    uint8_t r[3];
    if(!syn_query(0,r)||r[1]!=0x47)return 0;
    if(!syn_query(3,r)||!(r[2]&0x80))return 0;
    return syn_arg(0x80)&&mouse_write(0xf3)&&mouse_write(0x14);
}

void mouse_set_bounds(int width, int height)
{
    if (width > 0)
        screen_w = width;
    if (height > 0)
        screen_h = height;
    if (mouse_x >= screen_w)
        mouse_x = screen_w - 1;
    if (mouse_y >= screen_h)
        mouse_y = screen_h - 1;
}

int mouse_init(int width, int height)
{
    if (width > 0)
        screen_w = width;

    if (height > 0)
        screen_h = height;

    mouse_x = screen_w / 2;
    mouse_y = screen_h / 2;
    buttons = 0;
    packet_index = 0;

    /* Enable the auxiliary PS/2 port. */
    if (!controller_command(0xA8))
        return 0;

    /* Read the controller configuration byte. */
    if (!controller_command(0x20))
        return 0;

    uint8_t config;

    if (!controller_read(&config))
        return 0;

    /* Polling mode: disable IRQ1 and IRQ12. */
    config &= (uint8_t)~0x03;

    /* Ensure the auxiliary port clock is enabled. */
    config &= (uint8_t)~0x20;

    if (!controller_command(0x60))
        return 0;

    if (!wait_input_empty())
        return 0;

    outb(0x60, config);

    if (!wait_input_empty())
        return 0;

    /* Reset mouse settings to defaults. */
    if (!mouse_write(0xF6))
        return 0;

    touchpad_active=0;
    if(touchpad_requested){
        if(!mouse_write(0xf5))return 0;
        if(syn_start()){touchpad_active=1;touchpad_reset(&tp);serial_print("INPUT: Synaptics absolute touchpad configured.\r\n");}
        else if(!mouse_write(0xf6))return 0;
    }
    /* Enable mouse data reporting. */
    if (!mouse_write(0xF4))
        return 0;

    return 1;
}

int mouse_poll(void)
{
    int ux,uy; uint8_t ub;
    if (usb_desktop_poll_mouse(&ux,&uy,&ub)) {
        int64_t x=(int64_t)mouse_x+ux,y=(int64_t)mouse_y+uy;
        mouse_x=x<0?0:x>=screen_w?screen_w-1:(int)x;
        mouse_y=y<0?0:y>=screen_h?screen_h-1:(int)y;
        buttons=ub; return 1;
    }
    uint8_t status = inb(0x64);

    /* Only read data belonging to the auxiliary PS/2 port. */
    if (!(status & 0x01) || !(status & 0x20))
        return 0;

    uint8_t data = inb(0x60);
    if (status & 0xc0) {
        packet_index = 0;
        touchpad_sync_reset(&tp);
        return 0;
    }

    if(touchpad_active){
        int dx,dy;uint8_t b;
        uint64_t now=timer_get_ticks();
        if(now-tp_last>=5)touchpad_sync_reset(&tp);
        tp_last=now;
        if(!touchpad_byte(&tp,data,&dx,&dy,&b))return 0;
        int64_t x=(int64_t)mouse_x+dx,y=(int64_t)mouse_y+dy;
        mouse_x=x<0?0:x>=screen_w?screen_w-1:(int)x;
        mouse_y=y<0?0:y>=screen_h?screen_h-1:(int)y;
        buttons=b;return 1;
    }
    /* Synchronize to the first byte of a standard 3-byte packet. */
    if (packet_index == 0 && !(data & 0x08))
        return 0;

    packet[packet_index++] = data;

    if (packet_index < 3)
        return 0;

    packet_index = 0;

    uint8_t flags = packet[0];

    /* Keep button transitions even if an axis overflows. */
    int dx = (flags & 0x40) ? 0 : packet[1] - ((flags & 0x10) ? 256 : 0);
    int dy = (flags & 0x80) ? 0 : packet[2] - ((flags & 0x20) ? 256 : 0);

    mouse_x += dx;
    mouse_y -= dy;

    if (mouse_x < 0)
        mouse_x = 0;

    if (mouse_y < 0)
        mouse_y = 0;

    if (mouse_x >= screen_w)
        mouse_x = screen_w - 1;

    if (mouse_y >= screen_h)
        mouse_y = screen_h - 1;

    buttons = flags & 0x07;

    return 1;
}

int mouse_get_x(void)
{
    return mouse_x;
}

int mouse_get_y(void)
{
    return mouse_y;
}

uint8_t mouse_get_buttons(void)
{
    return buttons;
}
