/* ============================================================================
 * hal_sonido.h: sonido minimo para KUBIX sobre perip_i2s (Equipo I).
 * ----------------------------------------------------------------------------
 * Una sola voz: un efecto a la vez. El nuevo reemplaza al anterior. Sin mezcla,
 * sin flash, sin tabla de nombres. Pensado para la CPU femtorv32 (sin multiplicar
 * ni dividir, poca RAM): audio_servicio() solo copia bytes del arreglo a la FIFO.
 *
 * Un sonido es un arreglo de muestras u8 (0x80 = 128 = silencio), a la frecuencia
 * de muestreo del I2S (SONIDO_FS). Se define en C (ver sonidos.c / sonidos.h).
 *
 * Uso:
 *   sonido_iniciar();                                  // una vez, al arranque
 *   sonido_reproducir(SONIDO_beep, SONIDO_beep_n);     // en un evento del juego
 *   ...
 *   audio_servicio();                                  // una vez por cuadro
 *
 * Sin audio_servicio() no suena nada. Hay que llamarlo al menos cada
 * SONIDO_NIVEL / SONIDO_FS (~32 ms); una vez por cuadro del juego alcanza.
 * El arreglo debe seguir existiendo mientras suena (const/static).
 * ========================================================================== */
#ifndef HAL_SONIDO_H
#define HAL_SONIDO_H

#include <stdint.h>
#include "i2s.h"

#ifndef DIV_SONIDO
#define DIV_SONIDO   53u      /* Fs = FCIA_FPGA/(32*53); ~16 kHz a 27 MHz */
#endif
#ifndef SONIDO_NIVEL
#define SONIDO_NIVEL 512u     /* muestras que audio_servicio() deja en la FIFO */
#endif

/* Frecuencia de muestreo real [Hz] (solo informativa / para calcular duraciones). */
#define SONIDO_FS     (FCIA_FPGA / (32u * DIV_SONIDO))

int sonido_iniciar(void);                              /* 0 si programa DIV y arranca el I2S */
void sonido_reproducir(const uint8_t *muestras, uint32_t n); /* dispara un sonido (reemplaza) */
void sonido_parar(void);                               /* corta el sonido actual */
int  sonido_sonando(void);                             /* 1 si hay algo sonando */
void audio_servicio(void);                             /* llena la FIFO (llamar por cuadro) */

#endif
