// sio_test.c - prueba del multijugador SIO (grupo MultijugadorRed)
//
// Se graba el mismo programa en las dos consolas. Cada vez que cambia algo
// imprime por la UART una linea con:
//   L nes ps2  -> botones de esta consola (perip_nes y perip_ps2)
//   R nes ps2  -> botones de la otra consola (lo que llega por el cable)
//   E          -> 1 si el enlace esta funcionando
// El programa no tiene que hacer nada para mandar los datos, eso lo hace el
// hardware solo. Aqui solo se leen los registros.

#include "../LIBFEMTORV32/HardwareConfig_bits.h"

#define REG(a) (*(volatile unsigned int *)(a))

static void uart_putc(char c)
{
    REG(UART_DATA) = c;
    REG(UART_CTRL) = UART_TX_WR;
    REG(UART_CTRL) = 0;
    while (REG(UART_CTRL) & UART_TX_BUSY)
        ;
}

static void uart_puts(const char *s)
{
    while (*s)
        uart_putc(*s++);
}

static void uart_hex8(unsigned int v)
{
    const char *dig = "0123456789ABCDEF";
    uart_putc(dig[(v >> 4) & 0xF]);
    uart_putc(dig[v & 0xF]);
}

int main(void)
{
    unsigned int antes = 0xFFFFFFFF;
    unsigned int enl_antes = 2;

    if (REG(SIO_STATUS) & (1 << 5))
        uart_puts("SIO maestro\n");
    else
        uart_puts("SIO esclavo\n");

    while (1) {
        unsigned int nes_l = REG(NES_DATA) & 0xFF;
        unsigned int ps2_l = REG(PS2_DATA) & 0xFF;
        unsigned int nes_r = REG(SIO_NES) & 0xFF;
        unsigned int ps2_r = REG(SIO_PS2) & 0xFF;
        unsigned int enl   = (REG(SIO_STATUS) >> 6) & 1;
        unsigned int ahora = (nes_l << 24) | (ps2_l << 16) | (nes_r << 8) | ps2_r;

        if (ahora != antes || enl != enl_antes) {
            uart_puts("L ");
            uart_hex8(nes_l);
            uart_putc(' ');
            uart_hex8(ps2_l);
            uart_puts(" R ");
            uart_hex8(nes_r);
            uart_putc(' ');
            uart_hex8(ps2_r);
            uart_puts(" E");
            uart_putc('0' + enl);
            uart_putc('\n');
            antes = ahora;
            enl_antes = enl;
        }
    }
    return 0;
}
