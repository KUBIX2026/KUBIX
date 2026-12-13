/* spiram_test.c: prueba de la SPI-RAM como RAM del procesador (KUBIX).
 *
 * Con el SoC sintetizado con SPIRAM (ver rtl/SOC.v), la RAM de la CPU es la
 * SPI-RAM: la pila y las variables viven ahi. Este programa arranca desde la
 * Flash (Makefile.boot, como uart_boot.c), pone la pila en la SPI-RAM
 * (crt0_min.S: sp = 0x20000) y prueba:
 *   1. palabras: escribe 256 palabras con un patron y las lee;
 *   2. sb / sh / lb / lbu / lh / lhu en los cuatro carriles de una palabra;
 *   3. la primera palabra (0x000000) y la ultima util (0x3FFFFC);
 *   4. la pila: una funcion recursiva de 300 niveles.
 * Informa por UART (57600 8N1) y termina con "SPIRAM-RAM: PASS" o
 * "SPIRAM-RAM: FAIL"; despues repite esa linea cada ~2 s (100000 vueltas de
 * ~550 ciclos: cada vuelta lee 5 instrucciones de la flash y usa la pila).
 *
 * Baremetal, sin .data ni .bss (boot_min.ld los descarta), sin mul/div
 * (rv32i): solo variables locales y punteros a direcciones fijas.
 *
 *   make -f Makefile.boot PROG=spiram_test        # -> spiram_test.bin
 *   make -f Makefile.boot PROG=spiram_test hex    # -> flash.hex (simulacion)
 */
#include <stdint.h>

#define UART_BASE 0x00400000u
#define UART_DATA (*(volatile uint32_t *)(UART_BASE + 0x08u))
#define UART_CTRL (*(volatile uint32_t *)(UART_BASE + 0x10u))
#define TX_WR   (1u << 0)
#define TX_BUSY (1u << 9)

#define BUF       ((volatile uint32_t *)0x00100000u)  /* 1 MB: lejos de la pila */
#define N_WORDS   256u
#define LANES     ((volatile uint32_t *)0x00100800u)
#define LAST      ((volatile uint32_t *)0x003FFFFCu)  /* debajo de la UART */

/* Puntero a una direccion fija que el compilador no puede ver. Hace falta
 * para la direccion 0: con -O2, gcc toma *(T *)0 como comportamiento
 * indefinido (puntero nulo) y en su lugar pone un trap (ebreak); el
 * FemtoRV32 decodifica ese ebreak como MRET, salta a mepc = 0 y se cuelga.
 * El asm vacio esconde el valor y el acceso se compila normal. */
static volatile uint32_t *dir_fija(uint32_t a)
{
    __asm__ volatile ("" : "+r"(a));
    return (volatile uint32_t *)a;
}

static void putc_uart(char c)
{
    while (UART_CTRL & TX_BUSY)
        ;
    UART_DATA = (uint32_t)(uint8_t)c;
    UART_CTRL = TX_WR;
    UART_CTRL = 0;
    while (UART_CTRL & TX_BUSY)
        ;
}

static void puts_uart(const char *s)
{
    while (*s)
        putc_uart(*s++);
}

static void hex_uart(uint32_t v)
{
    for (int i = 28; i >= 0; i -= 4)
        putc_uart("0123456789ABCDEF"[(v >> i) & 15u]);
}

static void line(const char *what, uint32_t errs)
{
    puts_uart(what);
    puts_uart(errs ? ": MAL, errores 0x" : ": OK\r\n");
    if (errs) {
        hex_uart(errs);
        puts_uart("\r\n");
    }
}

/* Suma 1..n por recursion. El arreglo volatile obliga a cada nivel a tener
 * su marco en la pila y a leerlo despues de la llamada (el compilador no
 * puede convertir la recursion en un bucle). */
static uint32_t __attribute__((noinline)) sum_rec(uint32_t n)
{
    volatile uint32_t marco[4];

    if (n == 0u)
        return 0u;
    marco[0] = n;
    marco[3] = ~n;
    return marco[0] + sum_rec(n - 1u) + (marco[3] ^ ~n);
}

int main(void)
{
    uint32_t total = 0u, errs;

    puts_uart("\r\nSPI-RAM como RAM de KUBIX\r\n");

    /* 1. palabras */
    errs = 0u;
    for (uint32_t i = 0u; i < N_WORDS; i++)
        BUF[i] = (0x00100000u + (i << 2)) ^ 0xA5A5A5A5u;
    for (uint32_t i = 0u; i < N_WORDS; i++)
        if (BUF[i] != ((0x00100000u + (i << 2)) ^ 0xA5A5A5A5u))
            errs++;
    line("palabras (256)", errs);
    total += errs;

    /* 2. bytes y medias palabras */
    errs = 0u;
    {
        volatile uint8_t  *b = (volatile uint8_t *)LANES;
        volatile uint16_t *h = (volatile uint16_t *)LANES;
        volatile int8_t   *sb = (volatile int8_t *)LANES;
        volatile int16_t  *sh = (volatile int16_t *)LANES;

        LANES[0] = 0x44332211u;
        b[0] = 0xA0u; b[1] = 0xA1u; b[2] = 0xA2u; b[3] = 0xA3u;   /* sb x4 */
        if (LANES[0] != 0xA3A2A1A0u) errs++;
        if (b[1] != 0xA1u || b[3] != 0xA3u) errs++;              /* lbu */
        if (sb[2] != (int8_t)0xA2) errs++;                       /* lb  */
        h[0] = 0xBEEFu; h[1] = 0x8001u;                           /* sh x2 */
        if (LANES[0] != 0x8001BEEFu) errs++;
        if (h[0] != 0xBEEFu) errs++;                              /* lhu */
        if (sh[1] != (int16_t)0x8001) errs++;                     /* lh  */
        LANES[1] = 0x00000000u;
        b[5] = 0x5Au;                                             /* otra palabra */
        if (LANES[1] != 0x00005A00u || LANES[0] != 0x8001BEEFu) errs++;
    }
    line("sb/sh/lb/lh", errs);
    total += errs;

    /* 3. extremos de la ventana de RAM */
    errs = 0u;
    {
        volatile uint32_t *first = dir_fija(0x00000000u);   /* ver dir_fija */
        *first = 0x12345678u;
        *LAST  = 0x87654321u;
        if (*first != 0x12345678u) errs++;
    }
    if (*LAST  != 0x87654321u) errs++;
    line("0x000000 y 0x3FFFFC", errs);
    total += errs;

    /* 4. pila: 300 niveles de recursion */
    errs = (sum_rec(300u) == 45150u) ? 0u : 1u;
    line("pila (300 niveles)", errs);
    total += errs;

    for (;;) {
        puts_uart(total ? "SPIRAM-RAM: FAIL\r\n" : "SPIRAM-RAM: PASS\r\n");
        for (volatile uint32_t i = 0u; i < 100000u; i++)
            ;
    }
    return 0;
}
