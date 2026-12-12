/* uart_boot.c: prueba de ARRANQUE por UART (camino B).
 *
 * Si el CPU arranca desde nuestra Flash, manda la letra 'K' por UART en
 * bucle. En el PC: screen /dev/ttyUSB1 57600  -> veras "KKKKK...".
 * Esto NO depende de pines de LED ni de polaridad: solo del UART.
 *
 * UART de KUBIX (peripheral_uart):
 *   base 0x00400000
 *   offset 0x08 = dato TX (byte a enviar)
 *   offset 0x10 = control: bit0=tx_wr (dispara envio), bit2=led
 *                 estado (lectura): bit9=tx_busy
 */
#include <stdint.h>

#define UART_BASE 0x00400000u
#define UART_DATA (*(volatile uint32_t *)(UART_BASE + 0x08u))
#define UART_CTRL (*(volatile uint32_t *)(UART_BASE + 0x10u))
#define TX_WR  (1u << 0)
#define TX_BUSY (1u << 9)

static void uart_putc(char c)
{
    /* espera a que el transmisor este libre */
    while (UART_CTRL & TX_BUSY)
        ;
    UART_DATA = (uint32_t)(uint8_t)c;  /* carga el byte */
    UART_CTRL = TX_WR;                 /* dispara el envio (tx_wr=1) */
    UART_CTRL = 0;                     /* baja tx_wr */
    while (UART_CTRL & TX_BUSY)        /* espera a que termine */
        ;
}

int main(void)
{
    for (;;) {
        uart_putc('K');
        /* pequena pausa para no saturar */
        for (volatile int i = 0; i < 100000; i++)
            ;
    }
    return 0;
}
