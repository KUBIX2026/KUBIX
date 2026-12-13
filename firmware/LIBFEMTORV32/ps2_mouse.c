#include "ps2_mouse.h"
#include "HardwareConfig_bits.h"

#define MMIO32(address) (*(volatile uint32_t *)(uintptr_t)(address))

void ps2_mouse_init(void) {
    MMIO32(PS2_MOUSE_INIT) = 1;
}

int ps2_mouse_interrupt_pending(void) {
    return (MMIO32(PS2_MOUSE_DONE) & 1u) != 0;
}

uint8_t ps2_mouse_read_event(void) {
    return (uint8_t)MMIO32(PS2_MOUSE_DATA);
}
