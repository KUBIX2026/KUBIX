#include <stdint.h>
#include "HardwareConfig_bits.h"
#include "ps2_mouse.h"

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define STAGE REG(0x1c00)
#define MATRIX 0x004a0000u
extern int UART_putchar(int);

void exit(int status) {
    (void)status;
    for (;;) {}
}

int main(void) {
    REG(0x1c04) = 0x1234abcd;
    if (REG(0x1c04) != 0x1234abcd) exit(1);
    STAGE = 1;
    ps2_mouse_init();
    if (REG(PS2_MOUSE_INIT) != 1) exit(2);
    REG(UART_SCREEN_DATA) = 0x53;
    REG(UART_SCREEN_CTRL) = UART_TX_WR;
    REG(UART_SCREEN_CTRL) = 0;
    UART_putchar('K');
    STAGE = 2;

    REG(I2C_PRESCALER) = 64;
    if (REG(I2C_PRESCALER) != 64) exit(3);
    REG(I2C_CTRL) = 0x5001;
    // Sin esclavo en 0x50 se espera NACK y liberación del bus.
    while (!(REG(I2C_STATUS) & 8)) {}
    STAGE = 3;
    for (unsigned i = 0; i < 16; ++i)
        REG(I2S_BASE + 8) = 0xd5;
    REG(I2S_BASE) = 1;
    while (!(REG(I2S_BASE + 4) & (1u << 20))) {}
    STAGE = 4;
    while (REG(MATRIX + 12) & 1) {}
    REG(MATRIX) = 0x12345678;
    REG(MATRIX + 4) = 0x6543abcd;
    REG(MATRIX + 8) = 1;
    while (!(REG(MATRIX + 12) & 4)) {}
    STAGE = 5;
    for (unsigned i = 0; i < 64; ++i)
        REG(HUB75_CTRL) = (i << 18) | 0x40000fff;
    STAGE = 6;
    while (REG(NES_DATA) != 2) {}
    STAGE = 7;
    while (REG(PS2_DATA) != 1) {}
    STAGE = 8;
    while (REG(SIO_NES) != 2 || REG(SIO_PS2) != 1) {}
    STAGE = 9;
    while (!ps2_mouse_interrupt_pending()) {}
    if (ps2_mouse_read_event() != 0x80 || ps2_mouse_interrupt_pending() ||
        REG(PS2_MOUSE_PACKETS) != 1) exit(10);
    STAGE = 10;
    exit(0);
}
