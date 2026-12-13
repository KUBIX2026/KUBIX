#ifndef KUBIX_BOTONES_H
#define KUBIX_BOTONES_H
/* Botones que se mantienen pulsados: control NES y teclado PS/2. */
#include <stdint.h>
#include "hub75.h"

#ifndef IO_BUTTONS
#define IO_BUTTONS 0x00490010u /* peripheral_nes, registro 0x10 */
#endif

static volatile uint8_t nes_controller_state = 0;
static volatile uint8_t ps2_controller_state = 0;

static uint8_t pad_held(void) {
  return nes_controller_state | ps2_controller_state;
}

#endif
