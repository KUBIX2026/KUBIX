/* Test de la matriz LED 8x32 (4 modulos MAX7219 en cascada).
 *
 * 1. Pruebas automaticas del controlador (registros MMIO). Salen por la UART
 *    a 57600 baudios como [OK] / [FALLO].
 * 2. Patrones visuales. La matriz no devuelve datos, asi que el cableado y la
 *    orientacion se comprueban mirando lo que describe cada linea de la UART.
 *
 * Se incluye desde main.c, igual que los juegos: `make main.prog` lo graba.
 */
#define KUBIX_MAX7219_IMPLEMENTATION
#include "../include/max7219.h"
#include <femtorv32.h>

/* Tiempo que permanece cada patron fijo. */
#ifndef TEST_MAX7219_STEP_MS
#define TEST_MAX7219_STEP_MS 1500u
#endif
/* Muy por encima de lo necesario: init ~1.5 ms, una trama ~0.1 ms. */
#define TEST_MAX7219_TIMEOUT_MS 50u

static int test_max7219_failures;

static void test_max7219_check(const char *name, int ok) {
  printf("[%s] %s\n", ok ? "OK" : "FALLO", name);
  if (!ok)
    test_max7219_failures++;
}

/* Espera a que (STATUS & mask) == value. Devuelve 0 si vence el plazo. */
static int test_max7219_wait(uint32_t mask, uint32_t value) {
  uint32_t start = (uint32_t)milliseconds();
  while ((IO_IN(KUBIX_MAX7219_STATUS) & mask) != value) {
    if ((uint32_t)milliseconds() - start > TEST_MAX7219_TIMEOUT_MS)
      return 0;
  }
  return 1;
}

static void test_max7219_controller(void) {
  const uint32_t busy = KUBIX_MAX7219_BUSY, done = KUBIX_MAX7219_DONE;

  test_max7219_check("secuencia de inicializacion terminada",
                     test_max7219_wait(KUBIX_MAX7219_INIT_DONE,
                                       KUBIX_MAX7219_INIT_DONE));
  test_max7219_check("controlador libre", test_max7219_wait(busy, 0));

  /* Fila 1 apagada en los cuatro modulos. */
  IO_OUT(KUBIX_MAX7219_DATA_LO, 0x01000100u);
  IO_OUT(KUBIX_MAX7219_DATA_HI, 0x01000100u);
  IO_OUT(KUBIX_MAX7219_CONTROL, KUBIX_MAX7219_START);
  test_max7219_check("START activa BUSY y borra DONE",
                     (IO_IN(KUBIX_MAX7219_STATUS) & (busy | done)) == busy);
  test_max7219_check("la trama termina con DONE",
                     test_max7219_wait(busy | done, done));
}

/* Refresca la matriz durante ms milisegundos. */
static void test_max7219_hold(uint32_t ms) {
  uint32_t start = (uint32_t)milliseconds(), now;
  do {
    now = (uint32_t)milliseconds();
    max7219_service(now);
  } while (now - start < ms);
}

static void test_max7219_visual(void) {
  printf("Todos los LED encendidos\n");
  for (unsigned y = 0; y < 8; y++)
    for (unsigned x = 0; x < 32; x++)
      max7219_pixel(x, y, 1);
  test_max7219_hold(TEST_MAX7219_STEP_MS);

  printf("Un LED: esquina superior izquierda\n");
  max7219_clear();
  max7219_pixel(0, 0, 1);
  test_max7219_hold(TEST_MAX7219_STEP_MS);

  printf("Numeros 1 2 3 4, uno por modulo, de izquierda a derecha\n");
  max7219_show_text("1 2 3 4"); /* cada 8 columnas, igual que los modulos */
  test_max7219_hold(TEST_MAX7219_STEP_MS);

  printf("Columna que avanza de izquierda a derecha\n");
  for (unsigned x = 0; x < 32; x++) {
    max7219_clear();
    for (unsigned y = 0; y < 8; y++)
      max7219_pixel(x, y, 1);
    test_max7219_hold(TEST_MAX7219_STEP_MS / 16);
  }

  printf("Fila que baja\n");
  for (unsigned y = 0; y < 8; y++) {
    max7219_clear();
    for (unsigned x = 0; x < 32; x++)
      max7219_pixel(x, y, 1);
    test_max7219_hold(TEST_MAX7219_STEP_MS / 8);
  }

  printf("Imagen de evento GOAL y despues marcador 12-34\n");
  max7219_show_score(12, 34);
  max7219_show_event(MAX7219_EVT_GOAL, (uint32_t)milliseconds(),
                     TEST_MAX7219_STEP_MS);
  test_max7219_hold(2 * TEST_MAX7219_STEP_MS);

  printf("Texto KUBIX (queda fijo)\n");
  max7219_show_text("KUBIX");
  test_max7219_hold(TEST_MAX7219_STEP_MS);
}

/* Devuelve el numero de pruebas automaticas fallidas. */
static int test_max7219(void) {
  test_max7219_failures = 0;
  printf("\n=== Test MAX7219 ===\n");
  max7219_init();
  test_max7219_controller();
  test_max7219_visual();
  printf("=== Fin: %d fallos del controlador ===\n", test_max7219_failures);
  return test_max7219_failures;
}
