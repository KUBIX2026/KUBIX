/* ============================================================================
 * audio_test.c: prueba del audio I2S de KUBIX (Equipo I), aparte del menu.
 * ----------------------------------------------------------------------------
 *   cd firmware/PROGRAMS && make audio_test.spiflash.bin BOARD=testbench
 *   (o, desde rtl:  make NANO9K.fw NANO9K_FW_PROG=audio_test)
 *
 * Reporta por la UART (57 600 baud):
 *   1. Lecturas del periferico: CLKDIV = 53 y STATUS con RUN = 1 y EMPTY = 1.
 *   2. Costo de audio_servicio(): ciclos para llenar la FIFO desde vacia.
 *   3. Un "beep" (La4 = 440 Hz, 150 ms) atendido cada ~1 ms: 0 huecos.
 *   4. Un sonido largo sin atender por 100 ms (> 64 ms de FIFO): la FIFO se
 *      vacia y sonido_huecos() lo detecta.
 *   5. (solo en la placa) Todos los efectos en orden, con 0.4 s entre cada uno.
 * Con -DSIMULACION se salta el paso 5 (rtl: make sim_audio).
 * ========================================================================== */
#include <stdint.h>
#include "femtorv32.h"
#include "include/i2s/i2s.c"
#include "include/i2s/hal_sonido.c"
#include "include/i2s/sonidos.c"

#define CICLOS_POR_MS (FCIA_FPGA / 1000u)

static inline uint32_t ciclos(void)
{
    uint32_t c;
    asm volatile("csrr %0, 0xC00" : "=r"(c));   /* CSR cycle */
    return c;
}

/* Espera ms milisegundos llamando a audio_servicio() cada ~cada_ms
 * (con cada_ms > ms no lo llama nunca). */
static void esperar(uint32_t ms, uint32_t cada_ms)
{
    uint32_t t0 = ciclos(), ultima = t0;
    uint32_t total = ms * CICLOS_POR_MS, paso = cada_ms * CICLOS_POR_MS;
    for (;;) {
        uint32_t t = ciclos();
        if ((uint32_t)(t - ultima) >= paso) {
            audio_servicio();
            ultima = t;
        }
        if ((uint32_t)(t - t0) >= total)
            return;
    }
}

/* Atiende el audio cada ~1 ms hasta que el sonido termina de salir. */
static void esperar_fin(void)
{
    while (sonido_sonando()) {
        audio_servicio();
        esperar(1, 1000);
    }
}

static int fallas = 0;

static void revisar(const char *que, int ok)
{
    printf("%s: %s\n", ok ? "PASA" : "FALLA", que);
    if (!ok)
        fallas++;
}

struct efecto { const char *nombre; const uint8_t *m; const uint32_t *n; };
#define EFECTO(x) { #x, SONIDO_##x, &SONIDO_##x##_n }
static const struct efecto efectos[] = {
    EFECTO(menu_mover), EFECTO(menu_ok), EFECTO(menu_atras), EFECTO(pausa),
    EFECTO(inicio), EFECTO(comer), EFECTO(rebote), EFECTO(punto),
    EFECTO(tetris_rotar), EFECTO(tetris_fijar), EFECTO(tetris_linea),
    EFECTO(tetris_cuatro), EFECTO(explosion), EFECTO(snake_muere),
    EFECTO(space_muere), EFECTO(game_over),
};

int main(void)
{
    printf("audio_test: Fs = %d Hz (DIV = %d)\n", SONIDO_FS, DIV_SONIDO);

    /* 1. Lecturas: si el mux de lectura de SOC.v o el d_out registrado
     *    fallaran, aqui saldria 0 o basura. */
    revisar("sonido_iniciar() = 0", sonido_iniciar() == 0);
    uint32_t div = I2S_CLKDIV, st = I2S_STATUS;
    printf("CLKDIV = %d, STATUS = %x\n", (int)div, (unsigned)st);
    revisar("CLKDIV lee 53", div == DIV_SONIDO);
    revisar("STATUS: RUN = 1, EMPTY = 1, nivel 0",
            (st & I2S_ST_RUN) && (st & I2S_ST_EMPTY) && i2s_level(st) == 0);

    /* 2. Costo: sonido_reproducir() llena la FIFO desde vacia (1020 muestras). */
    uint32_t t0 = ciclos();
    SONAR(game_over);
    uint32_t dt = ciclos() - t0;
    uint32_t nivel = i2s_nivel();
    printf("llenar %d muestras: %d ciclos\n", (int)nivel, (int)dt);
    revisar("la FIFO queda casi llena", nivel >= 900);
    sonido_parar();
    revisar("sonido_parar() vacia la FIFO", (I2S_STATUS & I2S_ST_EMPTY) != 0);

    /* 3. Beep atendido cada ~1 ms: no debe haber huecos. */
    uint32_t h0 = sonido_huecos();
    SONAR(beep);
    esperar_fin();
    printf("beep: huecos = %d\n", (int)(sonido_huecos() - h0));
    revisar("beep sin huecos", sonido_huecos() == h0);
    esperar(5, 1);

    /* 4. Sonido largo sin atender 100 ms: la FIFO (64 ms) se vacia. */
    h0 = sonido_huecos();
    SONAR(game_over);
    esperar(100, 1000);          /* no llama a audio_servicio() */
    audio_servicio();
    printf("sin atender 100 ms: huecos = %d\n", (int)(sonido_huecos() - h0));
    revisar("el hueco se detecta", sonido_huecos() > h0);
    sonido_parar();

    printf("audio_test: %s (%d fallas)\n", fallas ? "FALLA" : "PASA", fallas);

#ifndef SIMULACION
    /* 5. Todos los efectos, para oirlos en la placa. */
    for (;;) {
        for (uint32_t i = 0; i < sizeof efectos / sizeof efectos[0]; i++) {
            printf("%s\n", efectos[i].nombre);
            sonido_reproducir(efectos[i].m, *efectos[i].n);
            esperar_fin();
            esperar(400, 1);
        }
    }
#else
    for (;;)
        ;
#endif
    return 0;
}
