#ifndef TEXT_H
#define TEXT_H

#include "font3x5.h"
#include "hub75.h"

/* Texto en la pantalla HUB75 con la fuente 3x5 de font3x5.h. Solo pinta los
 * pixeles de las letras; no borra lo que hay alrededor. Con scale = 2 cada
 * pixel de la letra ocupa 2x2. */

static inline void text_draw(uint32_t layer, int x, int y, const char *text,
                             uint32_t color, int scale) {
  for (; *text; text++, x += (FONT3X5_W + 1) * scale) {
    const uint8_t *rows = font3x5_glyph(*text);
    if (!rows)
      continue;
    for (int row = 0; row < FONT3X5_H; row++)
      for (int col = 0; col < FONT3X5_W; col++)
        if (rows[row] & (4 >> col))
          fill_rect(layer, x + col * scale, y + row * scale, scale, scale,
                    color);
  }
}

/* Igual, centrado en los 64 px de ancho. */
static inline void text_draw_centered(uint32_t layer, int y, const char *text,
                                      uint32_t color, int scale) {
  text_draw(layer, (64 - font3x5_width(text) * scale) / 2, y, text, color,
            scale);
}

#endif
