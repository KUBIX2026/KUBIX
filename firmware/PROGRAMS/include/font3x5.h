#ifndef FONT3X5_INCLUDED
#define FONT3X5_INCLUDED

#include <stdint.h>

/* Fuente de 3x5 pixeles para escribir en la pantalla principal.
 * Cada caracter son 5 filas de 3 bits; el bit 2 (valor 4) es la columna
 * izquierda. Ejemplo, la A:  .#.  #.#  ###  #.#  #.#  ->  {2, 5, 7, 5, 5}
 * Mientras el equipo de pantallas no tenga texto por hardware, el texto se
 * dibuja por software con esta tabla. */

#define FONT3X5_W 3
#define FONT3X5_H 5

static const uint8_t font3x5_digits[10][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7},
    {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1},
    {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};

static const uint8_t font3x5_letters[26][5] = {
    {2, 5, 7, 5, 5}, /* A */ {6, 5, 6, 5, 6}, /* B */ {3, 4, 4, 4, 3}, /* C */
    {6, 5, 5, 5, 6}, /* D */ {7, 4, 6, 4, 7}, /* E */ {7, 4, 6, 4, 4}, /* F */
    {3, 4, 5, 5, 3}, /* G */ {5, 5, 7, 5, 5}, /* H */ {7, 2, 2, 2, 7}, /* I */
    {1, 1, 1, 5, 2}, /* J */ {5, 5, 6, 5, 5}, /* K */ {4, 4, 4, 4, 7}, /* L */
    {5, 7, 7, 5, 5}, /* M */ {6, 5, 5, 5, 5}, /* N */ {2, 5, 5, 5, 2}, /* O */
    {6, 5, 6, 4, 4}, /* P */ {2, 5, 5, 6, 3}, /* Q */ {6, 5, 6, 5, 5}, /* R */
    {3, 4, 2, 1, 6}, /* S */ {7, 2, 2, 2, 2}, /* T */ {5, 5, 5, 5, 7}, /* U */
    {5, 5, 5, 5, 2}, /* V */ {5, 5, 7, 7, 5}, /* W */ {5, 5, 2, 5, 5}, /* X */
    {5, 5, 2, 2, 2}, /* Y */ {7, 1, 2, 4, 7}, /* Z */
};

static const uint8_t font3x5_colon[5] = {0, 2, 0, 2, 0}; /* : */

/* Filas del caracter, o 0 si no tiene dibujo (espacio u otro simbolo). */
static inline const uint8_t *font3x5_glyph(char ch) {
  if (ch >= '0' && ch <= '9')
    return font3x5_digits[ch - '0'];
  if (ch >= 'A' && ch <= 'Z')
    return font3x5_letters[ch - 'A'];
  if (ch == ':')
    return font3x5_colon;
  return 0;
}

/* Ancho en pixeles de un texto (1 pixel de separacion entre caracteres). */
static inline int font3x5_width(const char *text) {
  int n = 0;
  while (text[n])
    n++;
  return n ? n * (FONT3X5_W + 1) - 1 : 0;
}

/* Agrega el numero al final de text. No divide: la CPU es RV32I y no tiene
 * division por hardware. text necesita espacio para 5 cifras mas. */
static inline void font3x5_append_number(char *text, uint16_t value) {
  static const uint16_t powers[] = {10000, 1000, 100, 10, 1};
  int started = 0;
  while (*text)
    text++;
  for (int i = 0; i < 5; i++) {
    char digit = '0';
    while (value >= powers[i]) {
      value -= powers[i];
      digit++;
    }
    if (digit != '0' || started || i == 4) {
      *text++ = digit;
      started = 1;
    }
  }
  *text = 0;
}

#endif
