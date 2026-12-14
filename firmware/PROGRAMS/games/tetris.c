#include "../include/hub75.h"
#include "../tetris_assets.h"
#include "tetris_logic.h"
#include "tetris_logic.c"

#define TETRIS_CELL 3
#define TETRIS_BOARD_X 1
#define TETRIS_BOARD_Y 2
#define TETRIS_PANEL_X 34
#define TETRIS_TICK_MS 20

static EstadoTetris tetris;
static GameMode tetris_mode;
static uint8_t pending_move;
static uint8_t pending_rotate;
static uint8_t pending_drop;
static uint8_t nes_controller_state;
static uint8_t ps2_controller_state;

static const uint16_t *const block_assets[TETRIS_PIEZAS] = {
    BloqueI, BloqueO, BloqueT, BloqueS, BloqueZ, BloqueJ, BloqueL};

static const uint8_t digit_font[10][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 1, 7},
    {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7},
    {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7},
    {7, 5, 7, 1, 7}};

static void draw_digit(int x, int y, int digit, uint32_t color) {
  int row, col;
  for (row = 0; row < 5; row++)
    for (col = 0; col < 3; col++)
      if (digit_font[digit][row] & (1 << (2 - col)))
        hub75_draw_pixel(LAYER_SPRITE, x + col, y + row, color);
}

static void draw_number(int x, int y, uint32_t value, int digits) {
  int i;
  for (i = digits - 1; i >= 0; i--) {
    draw_digit(x + i * 4, y, value % 10, COLOR_WHITE);
    value /= 10;
  }
}

static void draw_cell(int col, int row, const uint16_t *asset) {
  if (row < 0 || row >= TETRIS_FILAS || col < 0 || col >= TETRIS_COLUMNAS)
    return;
  draw_asset(LAYER_SPRITE, TETRIS_BOARD_X + col * TETRIS_CELL,
             TETRIS_BOARD_Y + row * TETRIS_CELL, 3, 3, asset);
}

static void draw_piece(uint8_t type, uint8_t rot, int px, int py,
                       const uint16_t *asset) {
  const int8_t *shape = tetris_forma(type, rot);
  int i;
  for (i = 0; i < 4; i++, shape += 2)
    draw_cell(px + shape[0], py + shape[1] - TETRIS_FILAS_OCULTAS, asset);
}

static void draw_board(void) {
  int row, col;
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  fill_rect(LAYER_BG, TETRIS_BOARD_X - 1, TETRIS_BOARD_Y - 1,
            TETRIS_COLUMNAS * TETRIS_CELL + 2, TETRIS_FILAS * TETRIS_CELL + 2,
            0x333);
  fill_rect(LAYER_BG, TETRIS_BOARD_X, TETRIS_BOARD_Y,
            TETRIS_COLUMNAS * TETRIS_CELL, TETRIS_FILAS * TETRIS_CELL, 0x001);

  for (row = 0; row < TETRIS_FILAS; row++)
    for (col = 0; col < TETRIS_COLUMNAS; col++) {
      uint8_t cell = tetris_celda(&tetris, col, row);
      if (cell)
        draw_cell(col, row, block_assets[cell - 1]);
    }

  if (!tetris.juego_terminado) {
    int shadow = tetris_sombra_py(&tetris);
    if (shadow != tetris.py)
      draw_piece(tetris.tipo, tetris.rot, tetris.px, shadow, BloqueSombra);
    draw_piece(tetris.tipo, tetris.rot, tetris.px, tetris.py,
               block_assets[tetris.tipo]);
  }
}

static void draw_next(void) {
  const int8_t *shape = tetris_forma(tetris.siguiente, 0);
  int i;
  int min_x = 4, min_y = 4, max_x = 0, max_y = 0;
  for (i = 0; i < 4; i++, shape += 2) {
    if (shape[0] < min_x) min_x = shape[0];
    if (shape[0] > max_x) max_x = shape[0];
    if (shape[1] < min_y) min_y = shape[1];
    if (shape[1] > max_y) max_y = shape[1];
  }
  int x0 = TETRIS_PANEL_X + (28 - (max_x - min_x + 1) * 3) / 2 - min_x * 3;
  int y0 = 5 + (14 - (max_y - min_y + 1) * 3) / 2 - min_y * 3;
  shape = tetris_forma(tetris.siguiente, 0);
  for (i = 0; i < 4; i++, shape += 2)
    draw_asset(LAYER_SPRITE, x0 + shape[0] * 3, y0 + shape[1] * 3, 3, 3,
               block_assets[tetris.siguiente]);
}

/* Cooperative arena: one 16-column board, not two independent halves. */
#define TETRIS_MULTI_COLUMNS 16
#define TETRIS_MULTI_ROWS (TETRIS_FILAS + TETRIS_FILAS_OCULTAS)
#define TETRIS_MULTI_CELL 3
#define TETRIS_MULTI_BOARD_X 1
#define TETRIS_MULTI_BOARD_Y 2
#define TETRIS_MULTI_PANEL_X 51
#define COOP_BUTTON_UP (1u << 4)
#define COOP_BUTTON_DOWN (1u << 5)
#define COOP_BUTTON_LEFT (1u << 6)
#define COOP_BUTTON_RIGHT (1u << 7)
#define COOP_BUTTON_A (1u << 0)
#define COOP_BUTTON_B (1u << 1)
#define COOP_BUTTON_START (1u << 3)

typedef struct {
  uint8_t type;
  uint8_t rot;
  int8_t x;
  int8_t y;
  uint8_t gravity;
  uint8_t finished;
} CoopPiece;

static uint8_t coop_board[TETRIS_MULTI_ROWS][TETRIS_MULTI_COLUMNS];
static EstadoTetris tetris_p2; /* lo lee efectos.c */
static EstadoTetris coop_random;
static CoopPiece coop_p1;
static CoopPiece coop_p2;
static uint8_t coop_next_p1;
static uint8_t coop_next_p2;
static uint32_t coop_score;
static uint16_t coop_lines;
static uint8_t coop_game_over;

static uint8_t coop_take_distinct(uint8_t *next, uint8_t different_from) {
  uint8_t result = *next;
  *next = tetris_robar_pieza(&coop_random);
  for (int tries = 0; *next == different_from && tries < TETRIS_PIEZAS;
       tries++)
    *next = tetris_robar_pieza(&coop_random);
  return result;
}

static int coop_piece_has_cell(const CoopPiece *piece, int x, int y) {
  const int8_t *shape = tetris_forma(piece->type, piece->rot);
  for (int i = 0; i < 4; i++, shape += 2)
    if (piece->x + shape[0] == x && piece->y + shape[1] == y)
      return 1;
  return 0;
}

static void coop_piece_x_bounds(uint8_t type, uint8_t rot, int *min_x,
                                int *max_x) {
  const int8_t *shape = tetris_forma(type, rot);
  *min_x = 4;
  *max_x = -1;
  for (int i = 0; i < 4; i++, shape += 2) {
    if (shape[0] < *min_x) *min_x = shape[0];
    if (shape[0] > *max_x) *max_x = shape[0];
  }
}

static int coop_piece_width(uint8_t type, uint8_t rot) {
  int min_x, max_x;
  coop_piece_x_bounds(type, rot, &min_x, &max_x);
  return max_x - min_x + 1;
}

static int coop_columns_overlap(const CoopPiece *piece, int x, uint8_t rot,
                                const CoopPiece *other) {
  if (!other || other->finished)
    return 0;
  int min_x, max_x, other_min_x, other_max_x;
  coop_piece_x_bounds(piece->type, rot, &min_x, &max_x);
  coop_piece_x_bounds(other->type, other->rot, &other_min_x, &other_max_x);
  return x + min_x <= other->x + other_max_x &&
         x + max_x >= other->x + other_min_x;
}

static int coop_solid_collision(const CoopPiece *piece, int x, int y,
                                uint8_t rot) {
  const int8_t *shape = tetris_forma(piece->type, rot);
  for (int i = 0; i < 4; i++, shape += 2) {
    int cell_x = x + shape[0];
    int cell_y = y + shape[1];
    if (cell_x < 0 || cell_x >= TETRIS_MULTI_COLUMNS ||
        cell_y < 0 || cell_y >= TETRIS_MULTI_ROWS ||
        coop_board[cell_y][cell_x])
      return 1;
  }
  return 0;
}

static int coop_collision(const CoopPiece *piece, int x, int y, uint8_t rot,
                          const CoopPiece *other) {
  if (coop_columns_overlap(piece, x, rot, other))
    return 1;
  if (coop_solid_collision(piece, x, y, rot))
    return 1;
  const int8_t *shape = tetris_forma(piece->type, rot);
  for (int i = 0; i < 4; i++, shape += 2) {
    int cell_x = x + shape[0];
    int cell_y = y + shape[1];
    if (other && !other->finished && coop_piece_has_cell(other, cell_x, cell_y))
      return 1;
  }
  return 0;
}

static int coop_swept_clear(const CoopPiece *piece, int x, int y,
                            uint8_t rot, const CoopPiece *other) {
  CoopPiece test = *piece;
  test.rot = rot;
  int current_x = piece->x;
  int current_y = piece->y;
  while (current_x != x || current_y != y) {
    if (current_x < x) current_x++;
    if (current_x > x) current_x--;
    if (current_y < y) current_y++;
    if (current_y > y) current_y--;
    if (coop_collision(&test, current_x, current_y, rot, other))
      return 0;
  }
  return !coop_collision(&test, x, y, rot, other);
}

static int coop_try_position(CoopPiece *piece, int x, int y,
                             const CoopPiece *other) {
  if (!coop_swept_clear(piece, x, y, piece->rot, other))
    return 0;
  piece->x = (int8_t)x;
  piece->y = (int8_t)y;
  return 1;
}

static int coop_try_horizontal(CoopPiece *piece, int direction,
                                const CoopPiece *other) {
  int min_x, max_x;
  coop_piece_x_bounds(piece->type, piece->rot, &min_x, &max_x);
  int candidate = piece->x + direction;
  while (candidate + min_x >= 0 &&
         candidate + max_x < TETRIS_MULTI_COLUMNS) {
    if (coop_solid_collision(piece, candidate, piece->y, piece->rot))
      return 0;
    if (!coop_columns_overlap(piece, candidate, piece->rot, other) &&
        !coop_collision(piece, candidate, piece->y, piece->rot, other)) {
      piece->x = (int8_t)candidate;
      return 1;
    }
    /* Only an active piece may be jumped over. Solid blocks stop the scan. */
    candidate += direction;
  }
  return 0;
}

static int coop_rotate(CoopPiece *piece, int direction, const CoopPiece *other) {
  if (piece->type == TETRIS_O)
    return 0;
  uint8_t next_rot = (uint8_t)((piece->rot + direction) & 3);
  const int8_t *kicks = tetris_kicks(piece->type, piece->rot, next_rot);
  for (int i = 0; i < 5; i++, kicks += 2) {
    int x = piece->x + kicks[0];
    int y = piece->y + kicks[1];
    if (coop_swept_clear(piece, x, y, next_rot, other)) {
      piece->rot = next_rot;
      piece->x = (int8_t)x;
      piece->y = (int8_t)y;
      return 1;
    }
  }
  return 0;
}

static void coop_clear_lines(void) {
  int destination = TETRIS_MULTI_ROWS - 1;
  int cleared = 0;
  for (int source = TETRIS_MULTI_ROWS - 1; source >= 0; source--) {
    int full = 1;
    for (int col = 0; col < TETRIS_MULTI_COLUMNS; col++)
      if (!coop_board[source][col])
        full = 0;
    if (full) {
      cleared++;
      continue;
    }
    if (destination != source)
      for (int col = 0; col < TETRIS_MULTI_COLUMNS; col++)
        coop_board[destination][col] = coop_board[source][col];
    destination--;
  }
  while (destination >= 0) {
    for (int col = 0; col < TETRIS_MULTI_COLUMNS; col++)
      coop_board[destination][col] = 0;
    destination--;
  }
  if (cleared > 0) {
    static const uint16_t points[5] = {0, 100, 300, 500, 800};
    coop_score += points[cleared];
    coop_lines = (uint16_t)(coop_lines + cleared);
  }
}

static void coop_spawn(CoopPiece *piece, int preferred_x) {
  uint8_t *next = piece == &coop_p1 ? &coop_next_p1 : &coop_next_p2;
  CoopPiece *other = piece == &coop_p1 ? &coop_p2 : &coop_p1;
  uint8_t other_type = other->finished ? 255 : other->type;
  piece->type = coop_take_distinct(next, other_type);
  piece->rot = 0;
  piece->y = TETRIS_APARICION_Y;
  piece->gravity = 0;
  piece->finished = 1;

  int min_x, max_x;
  coop_piece_x_bounds(piece->type, piece->rot, &min_x, &max_x);
  int first_x = -min_x;
  int last_x = TETRIS_MULTI_COLUMNS - 1 - max_x;
  int preferred_valid = preferred_x >= first_x && preferred_x <= last_x;
  int preferred_blocked_by_solid =
      preferred_valid && coop_solid_collision(piece, preferred_x, piece->y,
                                              piece->rot);
  for (int offset = 0; offset <= last_x - first_x; offset++) {
    int candidate = offset == 0 ? preferred_x : first_x + offset - 1;
    if (candidate < first_x || candidate > last_x)
      continue;
    if (candidate == preferred_x && preferred_blocked_by_solid)
      break;
    if (coop_solid_collision(piece, candidate, piece->y, piece->rot))
      continue;
    if (!coop_columns_overlap(piece, candidate, piece->rot, other)) {
      piece->x = (int8_t)candidate;
      piece->finished = 0;
      break;
    }
  }

  if (coop_next_p1 == coop_next_p2) {
    if (piece == &coop_p1)
      coop_next_p1 = tetris_robar_pieza(&coop_random);
    else
      coop_next_p2 = tetris_robar_pieza(&coop_random);
  }
}

static void coop_lock(CoopPiece *piece) {
  const int8_t *shape = tetris_forma(piece->type, piece->rot);
  int hidden = 1;
  for (int i = 0; i < 4; i++, shape += 2) {
    int x = piece->x + shape[0];
    int y = piece->y + shape[1];
    if (x >= 0 && x < TETRIS_MULTI_COLUMNS && y >= 0 && y < TETRIS_MULTI_ROWS) {
      coop_board[y][x] = (uint8_t)(piece->type + 1);
      if (y >= TETRIS_FILAS_OCULTAS)
        hidden = 0;
    }
  }
  coop_clear_lines();
  coop_spawn(piece, piece == &coop_p1 ? 2 : 12);
  CoopPiece *other = piece == &coop_p1 ? &coop_p2 : &coop_p1;
  if (hidden || coop_collision(piece, piece->x, piece->y, piece->rot, other))
    piece->finished = 1;
}

static void coop_drop(CoopPiece *piece, const CoopPiece *other) {
  while (coop_try_position(piece, piece->x, piece->y + 1, other))
    ;
  coop_lock(piece);
}

/* Pulsaciones nuevas de cada jugador: se anotan en la interrupcion para que
 * un toque corto no se pierda mientras se dibuja. */
static volatile uint8_t coop_pulsado[2];
static uint32_t coop_repetir[2];

static void coop_update_piece(CoopPiece *piece, const CoopPiece *other,
                              uint8_t buttons, int spawn_x) {
  if (piece->finished)
    return;
  /* Una pulsacion mueve o gira una vez; dejar una direccion repite. */
  int j = piece == &coop_p2;
  uint8_t nuevos = coop_pulsado[j];
  coop_pulsado[j] = 0;
  uint32_t ahora = (uint32_t)milliseconds();
  if (nuevos & (COOP_BUTTON_LEFT | COOP_BUTTON_RIGHT))
    coop_repetir[j] = ahora + 300;
  else if ((int32_t)(ahora - coop_repetir[j]) >= 0) {
    nuevos |= buttons & (COOP_BUTTON_LEFT | COOP_BUTTON_RIGHT);
    coop_repetir[j] = ahora + 150;
  }
  if ((nuevos & COOP_BUTTON_LEFT) && !(nuevos & COOP_BUTTON_RIGHT))
    coop_try_horizontal(piece, -1, other);
  else if ((nuevos & COOP_BUTTON_RIGHT) && !(nuevos & COOP_BUTTON_LEFT))
    coop_try_horizontal(piece, 1, other);
  if (nuevos & COOP_BUTTON_A)
    coop_rotate(piece, 1, other);
  if (nuevos & (COOP_BUTTON_UP | COOP_BUTTON_START)) {
    coop_drop(piece, other);
    return;
  }

  uint8_t frames = tetris_frames_por_fila(0);
  if (buttons & COOP_BUTTON_DOWN || ++piece->gravity >= frames) {
    piece->gravity = 0;
    if (!coop_try_position(piece, piece->x, piece->y + 1, other))
      coop_lock(piece);
  }
  (void)spawn_x;
}

static void coop_init(void) {
  for (int row = 0; row < TETRIS_MULTI_ROWS; row++)
    for (int col = 0; col < TETRIS_MULTI_COLUMNS; col++)
      coop_board[row][col] = 0;
  tetris_inicializar(&coop_random, (uint32_t)milliseconds());
  coop_next_p1 = coop_random.siguiente;
  coop_next_p2 = tetris_robar_pieza(&coop_random);
  if (coop_next_p2 == coop_next_p1)
    coop_next_p2 = tetris_robar_pieza(&coop_random);
  coop_pulsado[0] = coop_pulsado[1] = 0;
  tetris.eventos = 0; /* que no suenen eventos viejos */
  coop_score = 0;
  coop_lines = 0;
  coop_game_over = 0;
  coop_p1.finished = 1;
  coop_p2.finished = 1;
  coop_spawn(&coop_p1, 2);
  coop_spawn(&coop_p2, 12);
  if (coop_collision(&coop_p1, coop_p1.x, coop_p1.y, coop_p1.rot, &coop_p2) ||
      coop_collision(&coop_p2, coop_p2.x, coop_p2.y, coop_p2.rot, &coop_p1))
    coop_game_over = 1;
}

static void draw_coop_cell(int col, int row, const uint16_t *asset) {
  if (col < 0 || col >= TETRIS_MULTI_COLUMNS || row < 0 || row >= TETRIS_FILAS)
    return;
  draw_asset(LAYER_SPRITE,
             TETRIS_MULTI_BOARD_X + col * TETRIS_MULTI_CELL,
             TETRIS_MULTI_BOARD_Y + row * TETRIS_MULTI_CELL,
             TETRIS_MULTI_CELL, TETRIS_MULTI_CELL, asset);
}

static void draw_coop_piece(const CoopPiece *piece, int y_offset,
                            const uint16_t *asset) {
  const int8_t *shape = tetris_forma(piece->type, piece->rot);
  for (int i = 0; i < 4; i++, shape += 2)
    draw_coop_cell(piece->x + shape[0], piece->y + shape[1] + y_offset,
                   asset);
}

static int coop_shadow_y(const CoopPiece *piece, const CoopPiece *other) {
  int y = piece->y;
  CoopPiece test = *piece;
  while (!coop_collision(&test, test.x, y + 1, test.rot, other))
    y++;
  return y;
}

static void draw_coop_preview(uint8_t type, int y) {
  const int8_t *shape = tetris_forma(type, 0);
  fill_rect(LAYER_SPRITE, TETRIS_MULTI_PANEL_X, y, 12, 12, 0x333);
  fill_rect(LAYER_SPRITE, TETRIS_MULTI_PANEL_X + 1, y + 1, 10, 10,
            COLOR_BLACK);
  for (int i = 0; i < 4; i++, shape += 2)
    draw_asset(LAYER_SPRITE, TETRIS_MULTI_PANEL_X + 1 + shape[0] * 3,
               y + 1 + shape[1] * 3, 3, 3, block_assets[type]);
}

static void draw_shared_game(void) {
  cleanLayer(LAYER_SPRITE);
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  fill_rect(LAYER_BG, 0, 1, 50, 62, 0x333);
  fill_rect(LAYER_BG, TETRIS_MULTI_BOARD_X, TETRIS_MULTI_BOARD_Y,
            TETRIS_MULTI_COLUMNS * TETRIS_MULTI_CELL,
            TETRIS_FILAS * TETRIS_MULTI_CELL, 0x001);

  for (int row = 0; row < TETRIS_FILAS; row++)
    for (int col = 0; col < TETRIS_MULTI_COLUMNS; col++)
      if (coop_board[row + TETRIS_FILAS_OCULTAS][col])
        draw_coop_cell(col, row,
                       block_assets[coop_board[row + TETRIS_FILAS_OCULTAS][col] - 1]);

  if (!coop_p1.finished) {
    int shadow = coop_shadow_y(&coop_p1, &coop_p2);
    CoopPiece shadow_piece = coop_p1;
    shadow_piece.y = (int8_t)shadow;
    if (shadow != coop_p1.y)
      draw_coop_piece(&shadow_piece, -TETRIS_FILAS_OCULTAS, BloqueSombra);
    draw_coop_piece(&coop_p1, -TETRIS_FILAS_OCULTAS,
                    block_assets[coop_p1.type]);
  }
  if (!coop_p2.finished) {
    int shadow = coop_shadow_y(&coop_p2, &coop_p1);
    CoopPiece shadow_piece = coop_p2;
    shadow_piece.y = (int8_t)shadow;
    if (shadow != coop_p2.y)
      draw_coop_piece(&shadow_piece, -TETRIS_FILAS_OCULTAS, BloqueSombra);
    draw_coop_piece(&coop_p2, -TETRIS_FILAS_OCULTAS,
                    block_assets[coop_p2.type]);
  }
  draw_coop_preview(coop_next_p1, 3);
  draw_coop_preview(coop_next_p2, 17);
  draw_number(TETRIS_MULTI_PANEL_X, 33,
              coop_score > 999 ? 999 : coop_score, 3);
  draw_number(TETRIS_MULTI_PANEL_X, 47,
              coop_lines > 999 ? 999 : coop_lines, 3);
}

void tetris_set_controller_state(uint8_t nes_buttons, uint8_t ps2_buttons) {
  coop_pulsado[0] |= nes_buttons & (uint8_t)~nes_controller_state;
  coop_pulsado[1] |= ps2_buttons & (uint8_t)~ps2_controller_state;
  nes_controller_state = nes_buttons;
  ps2_controller_state = ps2_buttons;
}

static void huella_reiniciar(void);

void tetris_init(GameMode mode) {
  huella_reiniciar();
  tetris_mode = mode;
  if (tetris_mode == SINGLE)
    tetris_inicializar(&tetris, (uint32_t)milliseconds());
  else
    coop_init();
  pending_move = 0;
  pending_rotate = 0;
  pending_drop = 0;
  nes_controller_state = 0;
  ps2_controller_state = 0;
}

uint32_t tetris_get_score(void) {
  return tetris_mode == SINGLE ? tetris.puntaje : coop_score;
}

int tetris_input(int key) {
  if (key == BTN_B)
    return GAME_REQ_PAUSE;
  if (key == BTN_LEFT)
    pending_move = 1;
  else if (key == BTN_RIGHT)
    pending_move = 2;
  else if (key == BTN_DOWN)
    pending_move = 3;
  else if (key == BTN_UP)
    pending_drop = 1;
  else if (key == BTN_A)
    pending_rotate = 1;
  return GAME_DIRTY;
}

int tetris_tick(void) {
  if (tetris_mode != SINGLE) {
    coop_update_piece(&coop_p1, &coop_p2, nes_controller_state, 2);
    coop_update_piece(&coop_p2, &coop_p1, ps2_controller_state, 12);
    if (coop_p1.finished || coop_p2.finished)
      coop_game_over = 1;
    return coop_game_over ? GAME_REQ_OVER : GAME_DIRTY;
  }

  EntradaTetris input = {0, 0, 0, 0, 0, 0};
  if (tetris.juego_terminado)
    return GAME_REQ_OVER;
  if (pending_move == 1) input.izquierda = 1;
  if (pending_move == 2) input.derecha = 1;
  if (pending_move == 3) input.abajo = 1;
  input.caida_directa = pending_drop;
  input.rotar_der = pending_rotate == 1;
  input.rotar_izq = pending_rotate == 2;
  pending_move = 0;
  pending_drop = 0;
  pending_rotate = 0;
  tetris_actualizar(&tetris, input);
  return tetris.juego_terminado ? GAME_REQ_OVER : GAME_DIRTY;
}

static uint32_t huella_vista;
static uint8_t repintar = 1;

static void huella_reiniciar(void) { repintar = 1; }

static uint32_t mezclar(uint32_t h, uint32_t v) { return (h << 5) + h + v; }

static uint32_t huella(void) {
  uint32_t h = 5381;
  if (tetris_mode != SINGLE) {
    const CoopPiece *p[2] = {&coop_p1, &coop_p2};
    for (int i = 0; i < 2; i++) {
      h = mezclar(h, p[i]->type);
      h = mezclar(h, p[i]->rot);
      h = mezclar(h, p[i]->x);
      h = mezclar(h, p[i]->y);
      h = mezclar(h, p[i]->finished);
    }
    h = mezclar(h, coop_next_p1);
    h = mezclar(h, coop_next_p2);
    h = mezclar(h, coop_score);
    h = mezclar(h, coop_lines);
    for (int row = 0; row < TETRIS_MULTI_ROWS; row++)
      for (int col = 0; col < TETRIS_MULTI_COLUMNS; col++)
        h = mezclar(h, coop_board[row][col]);
    return h;
  }
  h = mezclar(h, tetris.tipo);
  h = mezclar(h, tetris.rot);
  h = mezclar(h, tetris.px);
  h = mezclar(h, tetris.py);
  h = mezclar(h, tetris.siguiente);
  h = mezclar(h, tetris.piezas);
  h = mezclar(h, tetris.puntaje);
  h = mezclar(h, tetris.lineas);
  return h;
}

void tetris_render(void) {
  uint32_t h = huella();
  if (!repintar && h == huella_vista)
    return;
  repintar = 0;
  huella_vista = h;
  if (tetris_mode != SINGLE) {
    draw_shared_game();
    return;
  }
  cleanLayer(LAYER_SPRITE);
  draw_board();
  draw_next();
  draw_number(TETRIS_PANEL_X + 5, 24, tetris.puntaje > 99999 ? 99999 : tetris.puntaje, 5);
  draw_number(TETRIS_PANEL_X + 8, 36, tetris.nivel + 1, 2);
  draw_number(TETRIS_PANEL_X + 8, 48, tetris.lineas > 999 ? 999 : tetris.lineas, 3);
}

void tetris_pause(void) {
  repintar = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(pongPause);
}

void tetris_game_over(void) {
  repintar = 1;
  tetris_render();
  repintar = 1; /* lo que venga despues repinta el tablero limpio */
  fill_rect(LAYER_SPRITE, 7, 14, 50, 20, COLOR_RED);
  fill_rect(LAYER_SPRITE, 9, 16, 46, 16, COLOR_BLACK);
  draw_number(22, 22, tetris_get_score() > 99999 ? 99999 : tetris_get_score(), 5);
}

void tetris_mode_menu(void) {
  repintar = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(MenuTetris);
}
