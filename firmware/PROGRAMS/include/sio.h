#ifndef SIO_H
#define SIO_H

/* Multijugador SIO (grupo MultijugadorRed).
 *
 * Enlace serial sincrono entre dos consolas KUBIX (una FPGA por pantalla).
 * Una consola es el maestro y la otra el esclavo; el rol se escoge al
 * sintetizar (SIO_ROL=maestro / SIO_ROL=esclavo) y se lee en STATUS.MASTER,
 * asi que el mismo programa corre en las dos.
 *
 * En cada intercambio las dos consolas se mandan al mismo tiempo una trama:
 *     0xAA | CMD | DATO1 | DATO2
 * La cabecera 0xAA la pone el hardware. Solo el maestro puede arrancar el
 * intercambio (genera SC a 100 kHz, unos 0,36 ms por trama). El esclavo
 * responde con lo que tenga cargado en TX_DATA, por eso el maestro ve el
 * estado del esclavo con un intercambio de retraso.
 *
 * Registros (base SIO_BASE = 0x004B0000):
 *   CTRL    (W)  [0] START (solo maestro)  [1] ACK_RX  [2] CLR_ERR
 *                Son pulsos, CTRL se lee en 0.
 *   STATUS  (R)  [0] BUSY  [1] RX_PENDING  [2] OVERRUN  [3] FRAME_ERR
 *                [4] TIMEOUT (esclavo)  [5] MASTER
 *   TX_DATA (RW) [23:16] CMD  [15:8] DATO1  [7:0] DATO2
 *   RX_DATA (R)  [31:24] 0xAA  [23:16] CMD  [15:8] DATO1  [7:0] DATO2
 * Ninguna lectura tiene efecto secundario: RX_PENDING solo baja con ACK_RX
 * y FRAME_ERR / TIMEOUT solo bajan con CLR_ERR.
 */

#include <stdint.h>
#include "HardwareConfig_bits.h"

#define SIO_REG(offset) \
  (*(volatile uint32_t *)((uintptr_t)(SIO_BASE) + (uintptr_t)(offset)))

#define SIO_CTRL    SIO_REG(SIO_CTRL_OFFSET)
#define SIO_STATUS  SIO_REG(SIO_STATUS_OFFSET)
#define SIO_TX      SIO_REG(SIO_TX_OFFSET)
#define SIO_RX      SIO_REG(SIO_RX_OFFSET)

/* bits de CTRL */
#define SIO_START       (1u << 0)
#define SIO_ACK_RX      (1u << 1)
#define SIO_CLR_ERR     (1u << 2)

/* bits de STATUS */
#define SIO_BUSY        (1u << 0)
#define SIO_RX_PENDING  (1u << 1)
#define SIO_OVERRUN     (1u << 2)
#define SIO_FRAME_ERR   (1u << 3)
#define SIO_TIMEOUT     (1u << 4)
#define SIO_MASTER      (1u << 5)

#define SIO_HEADER      0xAAu

/* comandos del juego (byte CMD) */
#define SIO_CMD_JUGADOR_MAESTRO  0x01u
#define SIO_CMD_JUGADOR_ESCLAVO  0x02u
#define SIO_CMD_PELOTA           0x03u
#define SIO_CMD_EVENTO           0xF0u
#define SIO_CMD_HANDSHAKE        0xF1u

typedef struct {
  uint8_t cmd;
  uint8_t d1;
  uint8_t d2;
} sio_trama_t;

/* Borra lo pendiente y los errores. */
void sio_init(void);

/* 1 si esta consola es el maestro. */
int sio_es_maestro(void);

/* Deja lista la trama del proximo intercambio. En el esclavo es la respuesta,
 * que sale cuando el maestro mande reloj. */
void sio_cargar(uint8_t cmd, uint8_t d1, uint8_t d2);

/* Solo maestro: manda START y espera a que termine la trama.
 * En el esclavo no hace nada y devuelve 0. */
int sio_intercambio(void);

/* Si hay una trama valida sin leer, la copia en t, manda ACK_RX y devuelve 1.
 * Si no hay nada nuevo devuelve 0. */
int sio_recibir(sio_trama_t *t);

/* Solo maestro: manda 0xF1 0xFF 0xEE hasta que el esclavo conteste lo mismo.
 * Devuelve 1 si hubo respuesta, 0 si se acabaron los intentos (cable suelto
 * o la otra consola apagada). */
int sio_handshake(uint32_t intentos);

uint32_t sio_estado(void);
void     sio_borrar_errores(void);

#endif
