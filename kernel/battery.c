#include "battery.h"
#include "smbus.h"
int battery_read(battery_info *out){
    uint16_t charge,status;
    if(!out||!smbus_init())return 0;
    if(!smbus_read_word(0x0b,0x0d,&charge)||charge>100)return 0;
    if(!smbus_read_word(0x0b,0x16,&status)||(status&15)||!(status&0x80))return 0;
    out->percent=charge;out->status=status;return 1;
}
