/* Prueba del multijugador SIO (grupo MultijugadorRed).
 *
 * El mismo programa va en las dos consolas. Cada una lee STATUS.MASTER:
 *  - esclavo: espera tramas y responde con DATO1 + 1. Al handshake responde
 *    con otro handshake.
 *  - maestro: hace el handshake y manda 6 tramas. Como el esclavo responde
 *    con lo que tenia cargado, la respuesta a la trama i llega en el
 *    intercambio i + 1. Se repite cada 2 segundos mas o menos.
 * El resultado sale por la UART de cada consola (57600 baudios).
 *
 *   cd firmware/PROGRAMS
 *   make sio_test.spiflash.bin BOARD=icebreaker
 */
#include <femtostdlib.h>
#include "sio.c"

#define INTENTOS_HANDSHAKE 50

#ifndef SIO_PAUSA
#define SIO_PAUSA 1000000   /* unos 2 s a 12 MHz */
#endif

static void pausa(void) {
  volatile uint32_t n;
  for (n = 0; n < SIO_PAUSA; n++)
    ;
}

static void imprimir_trama(const sio_trama_t *t) {
  print_hex_digits(t->cmd, 2);
  print_string(" ");
  print_hex_digits(t->d1, 2);
  print_string(" ");
  print_hex_digits(t->d2, 2);
}

static void esclavo(void) {
  sio_trama_t t;

  /* primero se carga la respuesta y despues se imprime: la UART es lenta
   * y el maestro puede empezar a mandar reloj mientras tanto */
  sio_cargar(SIO_CMD_HANDSHAKE, 0xFF, 0xEE);
  print_string("\nSIO esclavo listo\n");

  for (;;) {
    if (!sio_recibir(&t))
      continue;

    if (t.cmd == SIO_CMD_HANDSHAKE)
      sio_cargar(SIO_CMD_HANDSHAKE, 0xFF, 0xEE);
    else
      sio_cargar(SIO_CMD_JUGADOR_ESCLAVO, (uint8_t)(t.d1 + 1), t.d2);
  }
}

static void maestro_una_vez(void) {
  sio_trama_t t = {0, 0, 0};
  int i, fallas = 0;

  print_string("\nSIO maestro\n");
  if (!sio_handshake(INTENTOS_HANDSHAKE)) {
    print_string("handshake: sin respuesta, revisar cables\n");
    return;
  }
  print_string("handshake: OK\n");

  for (i = 0; i < 6; i++) {
    sio_cargar(SIO_CMD_JUGADOR_MAESTRO, (uint8_t)(0x10 + i), 0x55);
    sio_intercambio();

    print_string("envio 01 ");
    print_hex_digits(0x10 + i, 2);
    print_string(" 55 | recibo ");
    if (!sio_recibir(&t)) {
      print_string("nada: FALLA\n");
      fallas++;
      continue;
    }
    imprimir_trama(&t);

    /* en el intercambio 0 todavia llega el ultimo handshake */
    if (i == 0) {
      if (t.cmd == SIO_CMD_HANDSHAKE) {
        print_string(" (handshake anterior): OK\n");
      } else {
        print_string(": FALLA\n");
        fallas++;
      }
    } else if (t.cmd == SIO_CMD_JUGADOR_ESCLAVO && t.d1 == 0x10 + i && t.d2 == 0x55) {
      print_string(": OK\n");
    } else {
      print_string(": FALLA\n");
      fallas++;
    }
  }

  if (sio_estado() & SIO_FRAME_ERR) {
    print_string("FRAME_ERR encendido: FALLA\n");
    fallas++;
  }

  print_string("fallas: ");
  print_hex_digits(fallas, 2);
  print_string("\nFIN\n");
}

int main(void) {
  sio_init();

  if (!sio_es_maestro())
    esclavo();

  for (;;) {
    maestro_una_vez();
    pausa();
  }
  return 0;
}
