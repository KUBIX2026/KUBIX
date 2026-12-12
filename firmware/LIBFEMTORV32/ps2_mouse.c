#include "ps2_mouse.h"
#include "HardwareConfig_bits.h"

#define MMIO32(address) (*(volatile uint32_t *)(uintptr_t)(address))

uint32_t ps2_mouse_init(void) {
    uint32_t last_packet = MMIO32(PS2_MOUSE_PACKETS);
    MMIO32(PS2_MOUSE_INIT) = 1;
    return last_packet;
}

int ps2_mouse_poll(uint32_t *last_packet, uint8_t *buttons) {
    uint32_t packet;
    uint8_t sample;

    do {
        packet = MMIO32(PS2_MOUSE_PACKETS);
        if (packet == *last_packet)
            return 0;
        sample = (uint8_t)MMIO32(PS2_MOUSE_DATA);
    } while (packet != MMIO32(PS2_MOUSE_PACKETS));

    *last_packet = packet;
    *buttons = sample;
    return 1;
}
