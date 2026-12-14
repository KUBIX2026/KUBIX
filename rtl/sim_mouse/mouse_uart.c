#include "HardwareConfig_bits.h"
#include "ps2_mouse.h"

extern int UART_putchar(int c);

static void uart_text(const char *text) {
    while (*text)
        UART_putchar(*text++);
}

static void uart_hex(uint32_t value, unsigned digits) {
    static const char hex[] = "0123456789ABCDEF";
    while (digits) {
        --digits;
        UART_putchar(hex[(value >> (4 * digits)) & 0xf]);
    }
}

static void report_packet(uint32_t packet, uint8_t buttons) {
    uart_text("PKT=");
    uart_hex(packet, 8);
    uart_text(" OUT=");
    uart_hex(buttons, 2);
    uart_text("\r\n");
}

int main(void) {
    volatile uint32_t *const uart_status = (volatile uint32_t *)UART_CTRL;
    volatile const uint32_t *const uart_data = (volatile const uint32_t *)UART_DATA;
    uint32_t packet = 0;
    ps2_mouse_init();
    uint8_t buttons = 0;

    uart_text("PS/2 mouse UART\r\n");
    for (;;) {
        if (ps2_mouse_interrupt_pending()) {
            buttons = ps2_mouse_read_event();
            packet = *(volatile uint32_t *)PS2_MOUSE_PACKETS;
            report_packet(packet, buttons);
        }
        if (*uart_status & UART_RX_AVAIL) {
            uint8_t key = (uint8_t)*uart_data;
            *uart_status = UART_RX_ACK;
            *uart_status = 0;
            if (key == '?')
                report_packet(packet, buttons);
        }
    }
}

void exit(int status) {
    (void)status;
    for (;;)
        ;
}
