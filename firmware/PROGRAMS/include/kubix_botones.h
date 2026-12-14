#ifndef KUBIX_BOTONES_H
#define KUBIX_BOTONES_H
/* Botones que se mantienen pulsados: control NES y teclado PS/2. */
#include <stdint.h>

static volatile uint8_t pad_nes = 0;
static volatile uint8_t pad_ps2 = 0;

static uint8_t pad_held(void) { return pad_nes | pad_ps2; }

#endif
