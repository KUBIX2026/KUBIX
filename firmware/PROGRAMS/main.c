/* Prueba de bocina: un "bip" de ~1 kHz repetido.
 * Solo escribe registros: no depende de lecturas del periferico ni de la UART.
 * La FIFO se llena con el transmisor detenido, asi el tono no se entrecorta
 * aunque la CPU sea lenta. */
#include <stdint.h>
#include "include/i2s/i2s.h"
 
#define DIV_PRUEBA 53u /* 27 MHz / (32 * 53) = 15920 Hz (16 kHz -0.5 %) */
 
static void espera(void) {
  for (volatile uint32_t i = 0; i < 100000; i++)
    ;
}
 
int main(void) {
  for (;;) {
    I2S_CONTROL = 0; /* detener */
    espera();        /* silencio entre bips */
 
    I2S_CONTROL = I2S_CTRL_FLUSH | I2S_CTRL_CLR_ERR;
    I2S_CLKDIV = DIV_PRUEBA;
 
    /* Onda cuadrada de 16 muestras por periodo, a media escala */
    for (uint32_t n = 0; n < PROF_FIFO; n++)
      i2s_put((n & 8u) ? 192 : 64);
 
    I2S_CONTROL = I2S_CTRL_EN; /* suena ~64 ms */
    espera();
  }
}