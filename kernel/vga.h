#ifndef DEVIL_VGA_H
#define DEVIL_VGA_H

void vga_init(void);
const char *vga_status(void);
int vga_modes_available(void);
int vga_cycle_mode(int direction);

#endif
