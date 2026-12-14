/* ============================================================================
 * i2s.h: registros y funciones de bajo nivel de perip_i2s (KUBIX, Equipo I)
 * ----------------------------------------------------------------------------
 * La base y los offsets viven en HardwareConfig_bits.h (I2S_BASE = 0x0046_0000,
 * cs[6] en rtl/SOC.v). Solo accesos de 32 bits.
 *   +0x0 CONTROL R/W  [0] EN  [1] FLUSH (pulso)  [2] CLR_ERR (pulso)
 *   +0x4 STATUS  R    [10:0] LEVEL [16] EMPTY [17] FULL [18] UNDERFLOW
 *                     [19] OVERFLOW [20] RUN
 *   +0x8 DATA    W    [7:0] muestra u8 (WAV de 8 bits, silencio 0x80)
 *   +0xC CLKDIV  R/W  [15:0] DIV, Fs = FCIA_FPGA / (32 * DIV); DIV >= 4
 * Con la FIFO vacia el periferico transmite silencio (0) y marca UNDERFLOW.
 * ========================================================================== */
#ifndef I2S_H
#define I2S_H

#include <stdint.h>
#include "HardwareConfig_bits.h"

#define I2S_REG(offset)   (*(volatile uint32_t *)((uint32_t)(I2S_BASE) + (uint32_t)(offset)))
#define I2S_CONTROL       I2S_REG(I2S_CONTROL_OFFSET)
#define I2S_STATUS        I2S_REG(I2S_STATUS_OFFSET)
#define I2S_DATA          I2S_REG(I2S_DATA_OFFSET)
#define I2S_CLKDIV        I2S_REG(I2S_CLKDIV_OFFSET)

/* CONTROL */
#define I2S_CTRL_EN       (1u << 0)
#define I2S_CTRL_FLUSH    (1u << 1)
#define I2S_CTRL_CLR_ERR  (1u << 2)

/* STATUS */
#define I2S_ST_LEVEL      0x7FFu
#define I2S_ST_EMPTY      (1u << 16)
#define I2S_ST_FULL       (1u << 17)
#define I2S_ST_UNDERFLOW  (1u << 18)
#define I2S_ST_OVERFLOW   (1u << 19)
#define I2S_ST_RUN        (1u << 20)

/* Parametros del periferico (rtl/SOC.v: FCIA_FPGA = UART_CLK_FREQ) */
#ifndef FCIA_FPGA
#define FCIA_FPGA         27000000u              /* Tang Nano 9K */
#endif
#define FS_AUDIO          44100u
#define PROF_FIFO         1024u
#define DIV_MIN           4u
/* DIV_AUDIO = round(FCIA_FPGA / (32*FS_AUDIO)) = 19 con 27 MHz (9 con 12 MHz) */
#define DIV_AUDIO         ((FCIA_FPGA + 16u * FS_AUDIO) / (32u * FS_AUDIO))
/* Muestras por segundo reales, redondeadas: 44 408 con 27 MHz (41 667 con 12 MHz) */
#define FS_REAL           ((FCIA_FPGA + 16u * DIV_AUDIO) / (32u * DIV_AUDIO))

/* Nivel de la FIFO */
static inline uint32_t i2s_level(uint32_t st) { return st & I2S_ST_LEVEL; }

/* Muestras que hay ahora en la FIFO (0..PROF_FIFO) */
static inline uint32_t i2s_nivel(void) { return I2S_STATUS & I2S_ST_LEVEL; }

/* Escribe una muestra u8 sin mirar FULL: solo si el llamador ya sabe que hay
 * espacio (por ejemplo, porque leyo i2s_nivel() antes) */
static inline void i2s_put(uint8_t muestra) { I2S_DATA = muestra; }

/* Detiene el transmisor al final de la trama, vacia la FIFO, borra las
 * banderas y programa DIV. Devuelve 0 si CLKDIV quedo con el valor pedido. */
int  i2s_config(uint32_t div);

/* EN = 1 / EN = 0 (con EN = 0 la trama en curso termina y luego RUN = 0) */
void i2s_start(void);
void i2s_stop(void);

/* Escribe una muestra u8; espera mientras FULL = 1 */
void i2s_write(uint8_t muestra);

/* Borra UNDERFLOW y OVERFLOW sin cambiar EN */
void i2s_clear_errors(void);

#endif
