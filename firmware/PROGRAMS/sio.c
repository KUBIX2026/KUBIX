/* Driver del multijugador SIO (grupo MultijugadorRed).
 * Ver include/sio.h. Se incluye una sola vez desde el programa que lo use:
 *     #include "sio.c"
 */
#include "include/sio.h"

void sio_init(void) {
  SIO_CTRL = SIO_ACK_RX | SIO_CLR_ERR;
}

int sio_es_maestro(void) {
  return (SIO_STATUS & SIO_MASTER) != 0;
}

void sio_cargar(uint8_t cmd, uint8_t d1, uint8_t d2) {
  SIO_TX = ((uint32_t)cmd << 16) | ((uint32_t)d1 << 8) | d2;
}

int sio_intercambio(void) {
  if (!sio_es_maestro())
    return 0;

  while (SIO_STATUS & SIO_BUSY)
    ;
  SIO_CTRL = SIO_START;
  while (SIO_STATUS & SIO_BUSY)
    ;
  return 1;
}

int sio_recibir(sio_trama_t *t) {
  uint32_t rx;

  if (!(SIO_STATUS & SIO_RX_PENDING))
    return 0;

  rx = SIO_RX;                 /* una sola lectura */
  t->cmd = (uint8_t)(rx >> 16);
  t->d1  = (uint8_t)(rx >> 8);
  t->d2  = (uint8_t)rx;

  SIO_CTRL = SIO_ACK_RX;
  return 1;
}

int sio_handshake(uint32_t intentos) {
  sio_trama_t t;
  uint32_t i;

  sio_cargar(SIO_CMD_HANDSHAKE, 0xFF, 0xEE);

  for (i = 0; i < intentos; i++) {
    sio_intercambio();
    if (sio_recibir(&t) && t.cmd == SIO_CMD_HANDSHAKE &&
        t.d1 == 0xFF && t.d2 == 0xEE) {
      /* los intentos anteriores pudieron dejar FRAME_ERR si la otra consola
       * arranco despues; eso es normal y se borra aqui */
      sio_borrar_errores();
      return 1;
    }
  }
  return 0;
}

uint32_t sio_estado(void) {
  return SIO_STATUS;
}

void sio_borrar_errores(void) {
  SIO_CTRL = SIO_CLR_ERR;
}
