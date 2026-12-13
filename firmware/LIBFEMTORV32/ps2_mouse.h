#ifndef FEMTORV32_PS2_MOUSE_H
#define FEMTORV32_PS2_MOUSE_H

#include <stdint.h>

enum {
    PS2_MOUSE_LEFT_CLICK  = 1u << 0,
    PS2_MOUSE_RIGHT_CLICK = 1u << 1,
    PS2_MOUSE_WHEEL_NEG   = 1u << 2,
    PS2_MOUSE_WHEEL_POS   = 1u << 3,
    PS2_MOUSE_Y_POS       = 1u << 4,
    PS2_MOUSE_Y_NEG       = 1u << 5,
    PS2_MOUSE_X_NEG       = 1u << 6,
    PS2_MOUSE_X_POS       = 1u << 7
};

void ps2_mouse_init(void);
int ps2_mouse_interrupt_pending(void);
uint8_t ps2_mouse_read_event(void);

#endif
