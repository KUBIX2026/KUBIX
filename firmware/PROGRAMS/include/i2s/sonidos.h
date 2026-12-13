/* sonidos.h: arreglos de sonido en C para reproducir con hal_sonido.
 *
 *   #include "include/i2s/sonidos.h"
 *   sonido_reproducir(SONIDO_beep, SONIDO_beep_n); // despues de sonido_iniciar()
 *
 * Cada sonido es u8 a Fs = FCIA_FPGA/(32*DIV_SONIDO) (128 = silencio). Anadir
 * aqui el extern de cada arreglo nuevo que se defina en sonidos.c. */
#ifndef SONIDOS_H
#define SONIDOS_H

#include <stdint.h>

extern const uint8_t  SONIDO_beep[];
extern const uint32_t SONIDO_beep_n;

#endif
