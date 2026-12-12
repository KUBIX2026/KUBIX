#ifndef FEMTORV32_PS2_MOUSE_H
#define FEMTORV32_PS2_MOUSE_H

#include <stdint.h>

// Orden NES, igual que PS2_DATA para el teclado.
enum {
    PS2_MOUSE_A      = 1u << 0,
    PS2_MOUSE_B      = 1u << 1,
    PS2_MOUSE_SELECT = 1u << 2,
    PS2_MOUSE_START  = 1u << 3,
    PS2_MOUSE_UP     = 1u << 4,
    PS2_MOUSE_DOWN   = 1u << 5,
    PS2_MOUSE_LEFT   = 1u << 6,
    PS2_MOUSE_RIGHT  = 1u << 7
};

// Solicita el arranque del mouse y devuelve el contador inicial del lector.
uint32_t ps2_mouse_init(void);

// Retorna 1 al leer un nuevo paquete, incluso con botones iguales o en cero.
// last_packet se inicializa con ps2_mouse_init(); al retornar 0 no se modifica
// ninguno de los dos argumentos. Se conserva solo el último paquete del core.
int ps2_mouse_poll(uint32_t *last_packet, uint8_t *buttons);

#endif
