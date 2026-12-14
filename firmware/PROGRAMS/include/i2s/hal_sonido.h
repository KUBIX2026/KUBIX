/* ============================================================================
 * hal_sonido.h: sonido minimo para KUBIX sobre perip_i2s (Equipo I).
 * ----------------------------------------------------------------------------
 * Una sola voz: un efecto a la vez. El nuevo reemplaza al anterior en el acto
 * (FLUSH de la FIFO). Sin mezcla, sin tabla de nombres. Pensado para la CPU
 * femtorv32 (sin multiplicar ni dividir, poca RAM): audio_servicio() solo copia
 * bytes del arreglo a la FIFO.
 *
 * Un sonido es un arreglo de muestras u8 (0x80 = 128 = silencio), a la
 * frecuencia de muestreo del I2S (SONIDO_FS). Se define en C: sonidos.c y
 * sonidos.h los genera firmware/TOOLS/wav2sonidos.py (cd firmware/PROGRAMS &&
 * make sonidos). Los arreglos son const, asi que quedan en la flash.
 *
 * Uso:
 *   sonido_iniciar();                                  // una vez, al arranque
 *   SONAR(comer);                                      // en un evento del juego
 *   ...                                                // (= sonido_reproducir(SONIDO_comer, SONIDO_comer_n))
 *   audio_servicio();                                  // en cada vuelta del bucle
 *
 * Tiempos (27 MHz, DIV = 53, Fs = 15 919.8 Hz):
 *   - audio_servicio() deja la FIFO con SONIDO_NIVEL = 1020 muestras, o sea
 *     1020 / 15 919.8 = 64 ms de sonido por delante. Si el bucle tarda mas que
 *     eso entre dos llamadas, la FIFO se vacia, el periferico saca silencio
 *     (hueco) y sonido_huecos() lo cuenta.
 *   - Sin nada sonando, audio_servicio() vuelve en la primera comparacion: el
 *     periferico ya transmite silencio con la FIFO vacia, no hay que darselo.
 *   - audio_servicio() corre desde la RAM (seccion .fastcode, la copia
 *     crt0_spiflash.S) y lee las muestras de la flash de a 4 (una lectura SPI
 *     de 32 bits), porque cada lectura de la flash cuesta unos 66 ciclos.
 *
 * El arreglo debe seguir existiendo mientras suena (const/static).
 * ========================================================================== */
#ifndef HAL_SONIDO_H
#define HAL_SONIDO_H

#include <stdint.h>
#include "i2s.h"

#ifndef DIV_SONIDO
#define DIV_SONIDO   53u      /* Fs = FCIA_FPGA/(32*53) = 15 919.8 Hz a 27 MHz */
#endif
#ifndef SONIDO_NIVEL
#define SONIDO_NIVEL 1020u    /* muestras que audio_servicio() deja en la FIFO (<= PROF_FIFO) */
#endif

/* Frecuencia de muestreo real [Hz] (solo informativa / para calcular duraciones). */
#define SONIDO_FS     (FCIA_FPGA / (32u * DIV_SONIDO))

int  sonido_iniciar(void);                             /* 0 si programa DIV y arranca el I2S */
void sonido_reproducir(const uint8_t *muestras, uint32_t n); /* dispara un sonido (reemplaza) */
void sonido_parar(void);                               /* corta el sonido actual */
int  sonido_sonando(void);                             /* 1 si queda algo por sonar */
void audio_servicio(void);                             /* llena la FIFO (llamar seguido) */
uint32_t sonido_huecos(void);                          /* veces que la FIFO se vacio a mitad de un sonido */

#endif
