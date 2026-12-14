#include "snake.h"
#include "../include/M5STACK.h"
#include "../include/max7219.h"

#define SNAKE_TICK_MS 20 /* GAME_TICK_MS de main.c */
#define SNAKE_CELL 2
#define SNAKE_GRID_W 31
#define SNAKE_GRID_H 28
/* Pixel donde empieza el tablero. Alrededor va un marco blanco de 1 pixel
 * (columnas 0 y 63, filas 6 y 63); los bordes se traspasan. */
#define SNAKE_GRID_X 1
#define SNAKE_GRID_Y 7
#define SNAKE_FRAME_X (SNAKE_GRID_X - 1)
#define SNAKE_FRAME_Y (SNAKE_GRID_Y - 1)
#define SNAKE_FRAME_W (SNAKE_GRID_W * SNAKE_CELL + 2)
#define SNAKE_FRAME_H (SNAKE_GRID_H * SNAKE_CELL + 2)
/* Largo maximo: el programa tiene poca RAM (6 KB en el simulador). Al
 * llegar aqui la serpiente deja de crecer, pero sigue sumando puntos. */
#define SNAKE_MAX_LENGTH 256
#define SNAKE_START_LENGTH 4
#define SNAKE_TURN_QUEUE 2
#define SNAKE_STEP_START_MS 90
#define SNAKE_STEP_MIN_MS 40
#define SNAKE_STEP_FASTER_MS 2 /* cuanto se acelera con cada manzana */

/* Sprites originales de software_juegos/snake/include/assets.h. Son sprites
 * de 2x2; el HUB75 usa los 12 bits bajos como RGB444. */
static const uint16_t snake_apple_sprite[4] = {0x8A0, 0x8A0, 0x8A0, 0x8A0};
static const uint16_t snake_body1_sprite[4] = {0x7EE, 0x7EE, 0x7EE, 0x7EE};
static const uint16_t snake_body2_sprite[4] = {0x73F, 0x73F, 0x73F, 0x73F};
static const uint16_t snake_head1_sprite[4] = {0x7F7, 0x7F7, 0x7F7, 0x7F7};
static const uint16_t snake_head2_sprite[4] = {0xFDF, 0xFDF, 0xFDF, 0xFDF};

#define SNAKE_COLOR_BORDER COLOR_WHITE
#define SNAKE_COLOR_TITLE 0x8E4
#define SNAKE_COLOR_HINT 0x999

#define SNAKE_BUTTON_UP (1u << 4)
#define SNAKE_BUTTON_DOWN (1u << 5)
#define SNAKE_BUTTON_LEFT (1u << 6)
#define SNAKE_BUTTON_RIGHT (1u << 7)
#define SNAKE_BUTTON_A (1u << 0)
#define SNAKE_BUTTON_B (1u << 1)
#define SNAKE_BUTTON_START (1u << 3)

/* Ordenadas de a pares para que la opuesta de d sea d ^ 1. */
enum { SNAKE_UP, SNAKE_DOWN, SNAKE_LEFT, SNAKE_RIGHT };

typedef struct {
  uint8_t x, y;
} SnakeCell;

static SnakeCell snake_body[SNAKE_MAX_LENGTH]; /* snake_body[0]: la cabeza */
static int snake_length;
static int snake_dir;
static int snake_turns[SNAKE_TURN_QUEUE];
static int snake_turn_count;
static SnakeCell snake_apple;
static int snake_score;
static int snake_best;
static int snake_step_ms;
static int snake_elapsed_ms;
static uint32_t snake_rng = 0x2545F491;
static GameMode snake_mode;
static uint8_t snake_nes_buttons;
static uint8_t snake_ps2_buttons;

#define SNAKE_MULTI_PLAYERS 2
static SnakeCell multi_body[SNAKE_MULTI_PLAYERS][SNAKE_MAX_LENGTH];
static int multi_length[SNAKE_MULTI_PLAYERS];
static int multi_dir[SNAKE_MULTI_PLAYERS];
static int multi_score[SNAKE_MULTI_PLAYERS];
static uint8_t multi_alive[SNAKE_MULTI_PLAYERS];
static int multi_step_ms;
static int multi_elapsed_ms;
static SnakeCell multi_apple;
static int multi_needs_full_render;
static int multi_moved;

/* Lo que snake_render tiene que dibujar. */
static int snake_needs_full_render;
static int snake_moved;
static int snake_erase_tail;
static SnakeCell snake_old_tail;
static int snake_score_changed;

/* ---------------------------------------------------------------- reglas */

static uint32_t snake_random(void) { /* xorshift32 */
  snake_rng ^= snake_rng << 13;
  snake_rng ^= snake_rng >> 17;
  snake_rng ^= snake_rng << 5;
  return snake_rng;
}

static int snake_same(SnakeCell a, SnakeCell b) {
  return a.x == b.x && a.y == b.y;
}

static int snake_on_body(SnakeCell c) {
  for (int i = 0; i < snake_length; i++)
    if (snake_same(snake_body[i], c))
      return 1;
  return 0;
}

/* Pone la manzana en una casilla libre al azar. La serpiente ocupa a lo sumo
 * 256 de las 868 casillas, asi que casi siempre sale al primer intento. */
static void snake_place_apple(void) {
  SnakeCell c;
  do {
    c.x = (uint8_t)(snake_random() % SNAKE_GRID_W);
    c.y = (uint8_t)(snake_random() % SNAKE_GRID_H);
  } while (snake_on_body(c));
  snake_apple = c;
}

/* Guarda hasta dos giros para que dos toques rapidos no se pierdan.
 * Se descartan los repetidos y los que darian media vuelta. */
static void snake_queue_turn(int d) {
  int last = snake_turn_count ? snake_turns[snake_turn_count - 1] : snake_dir;
  if (snake_turn_count == SNAKE_TURN_QUEUE || d == last || d == (last ^ 1))
    return;
  snake_turns[snake_turn_count++] = d;
}

static SnakeCell snake_next_head(void) {
  SnakeCell c = snake_body[0];
  switch (snake_dir) {
  case SNAKE_UP:
    c.y = c.y ? c.y - 1 : SNAKE_GRID_H - 1;
    break;
  case SNAKE_DOWN:
    c.y = c.y + 1 < SNAKE_GRID_H ? c.y + 1 : 0;
    break;
  case SNAKE_LEFT:
    c.x = c.x ? c.x - 1 : SNAKE_GRID_W - 1;
    break;
  default:
    c.x = c.x + 1 < SNAKE_GRID_W ? c.x + 1 : 0;
    break;
  }
  return c;
}

/* Avanza una casilla. Devuelve 1 si la partida termina. */
static int snake_step(void) {
  if (snake_turn_count) {
    snake_dir = snake_turns[0];
    snake_turns[0] = snake_turns[1];
    snake_turn_count--;
  }
  SnakeCell head = snake_next_head();
  int ate = snake_same(head, snake_apple);

  /* Al comer, la cola se queda donde estaba y la serpiente crece. */
  int grow = ate && snake_length < SNAKE_MAX_LENGTH;
  snake_old_tail = snake_body[snake_length - 1];
  snake_erase_tail = !grow;
  if (grow)
    snake_length++;
  for (int i = snake_length - 1; i > 0; i--)
    snake_body[i] = snake_body[i - 1];
  snake_body[0] = head;
  snake_moved = 1;

  /* La cabeza si puede entrar a la casilla que acaba de dejar la cola. */
  for (int i = 1; i < snake_length; i++)
    if (snake_same(snake_body[i], head))
      return 1;

  if (ate) {
    snake_score++;
    pantallas_evento(PANT_CARITA);
    kubix_led_snake_apple((unsigned)snake_length, (unsigned)snake_score);
    snake_score_changed = 1;
    if (snake_step_ms > SNAKE_STEP_MIN_MS + SNAKE_STEP_FASTER_MS)
      snake_step_ms -= SNAKE_STEP_FASTER_MS;
    snake_place_apple();
  }
  return 0;
}

static int multi_same(SnakeCell a, SnakeCell b) {
  return a.x == b.x && a.y == b.y;
}

static int multi_on_body(int player, SnakeCell c) {
  for (int i = 0; i < multi_length[player]; i++)
    if (multi_same(multi_body[player][i], c))
      return 1;
  return 0;
}

static void multi_place_apple(void) {
  do {
    multi_apple.x = (uint8_t)(snake_random() % SNAKE_GRID_W);
    multi_apple.y = (uint8_t)(snake_random() % SNAKE_GRID_H);
  } while (multi_on_body(0, multi_apple) || multi_on_body(1, multi_apple));
}

static void multi_set_direction(int player, int direction) {
  if (!multi_alive[player] || direction == (multi_dir[player] ^ 1))
    return;
  multi_dir[player] = direction;
}

static void multi_read_controls(void) {
  /* Exactamente el mismo mapa que usa Tetris cooperativo y Pong:
   * P1/NES = WASD, P2/PS2 = flechas. Los estados son los registros de
   * botones ya normalizados por main.c. */
  for (int player = 0; player < SNAKE_MULTI_PLAYERS; player++) {
    uint8_t buttons = player == 0 ? snake_nes_buttons : snake_ps2_buttons;
    if (buttons & SNAKE_BUTTON_UP)
      multi_set_direction(player, SNAKE_UP);
    if (buttons & SNAKE_BUTTON_DOWN)
      multi_set_direction(player, SNAKE_DOWN);
    if (buttons & SNAKE_BUTTON_LEFT)
      multi_set_direction(player, SNAKE_LEFT);
    if (buttons & SNAKE_BUTTON_RIGHT)
      multi_set_direction(player, SNAKE_RIGHT);
  }
}

static int multi_next_head(int player, SnakeCell *next) {
  *next = multi_body[player][0];
  switch (multi_dir[player]) {
  case SNAKE_UP:
    next->y = next->y ? next->y - 1 : SNAKE_GRID_H - 1;
    break;
  case SNAKE_DOWN:
    next->y = next->y + 1 < SNAKE_GRID_H ? next->y + 1 : 0;
    break;
  case SNAKE_LEFT:
    next->x = next->x ? next->x - 1 : SNAKE_GRID_W - 1;
    break;
  default:
    next->x = next->x + 1 < SNAKE_GRID_W ? next->x + 1 : 0;
    break;
  }
  return 1;
}

static int multi_step_player(int player, SnakeCell next) {
  int other = player ^ 1;
  int ate = multi_same(next, multi_apple);
  int grow = ate && multi_length[player] < SNAKE_MAX_LENGTH;
  int new_length = multi_length[player] + grow;

  /* Both snakes collide with their own and the other snake's body. */
  for (int i = 0; i < multi_length[player] - (!grow); i++)
    if (multi_same(multi_body[player][i], next))
      return 1;
  for (int i = 0; i < multi_length[other]; i++)
    if (multi_same(multi_body[other][i], next))
      return 1;

  if (new_length > SNAKE_MAX_LENGTH)
    new_length = SNAKE_MAX_LENGTH;
  for (int i = new_length - 1; i > 0; i--)
    multi_body[player][i] = multi_body[player][i - 1];
  multi_body[player][0] = next;
  multi_length[player] = new_length;
  if (ate) {
    multi_score[player]++;
    pantallas_evento(PANT_CARITA);
    kubix_led_snake_apple((unsigned)multi_length[player],
                          (unsigned)(multi_score[0] + multi_score[1]));
    multi_place_apple();
  }
  return 0;
}

static int multi_tick(void) {
  multi_read_controls();
  SnakeCell next[2];
  int crash[2] = {0, 0};
  for (int player = 0; player < SNAKE_MULTI_PLAYERS; player++)
    if (multi_alive[player])
      multi_next_head(player, &next[player]);

  /* A simultaneous head-on collision eliminates both players. */
  if (multi_alive[0] && multi_alive[1] && multi_same(next[0], next[1]))
    crash[0] = crash[1] = 1;
  for (int player = 0; player < SNAKE_MULTI_PLAYERS; player++)
    if (multi_alive[player] && !crash[player])
      crash[player] = multi_step_player(player, next[player]);
  for (int player = 0; player < SNAKE_MULTI_PLAYERS; player++)
    if (crash[player])
      multi_alive[player] = 0;
  multi_moved = 1;
  return !multi_alive[0] && !multi_alive[1];
}

/* ---------------------------------------------------------------- dibujo */

static void snake_draw_cell(SnakeCell c, const uint16_t *sprite) {
  draw_asset(LAYER_SPRITE, SNAKE_GRID_X + c.x * SNAKE_CELL,
             SNAKE_GRID_Y + c.y * SNAKE_CELL, SNAKE_CELL, SNAKE_CELL, sprite);
}

static void snake_draw_apple(void) {
  snake_draw_cell(snake_apple, snake_apple_sprite);
}

/* Puntaje a la izquierda y record a la derecha de la franja de arriba. */
static void snake_draw_score(void) {
  char score[6] = "";
  char best[9] = "HI ";
  font3x5_append_number(score, (uint16_t)snake_score);
  font3x5_append_number(best, (uint16_t)snake_best);
  fill_rect(LAYER_SPRITE, 0, 0, 64, FONT3X5_H, TRANSPARENT);
  text_draw(LAYER_SPRITE, 1, 0, score, COLOR_WHITE, 1);
  text_draw(LAYER_SPRITE, 63 - font3x5_width(best), 0, best, SNAKE_COLOR_HINT,
            1);
}

static void multi_draw_all(void) {
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  fill_rect(LAYER_BG, SNAKE_FRAME_X, SNAKE_FRAME_Y, SNAKE_FRAME_W, 1,
            SNAKE_COLOR_BORDER);
  fill_rect(LAYER_BG, SNAKE_FRAME_X, SNAKE_FRAME_Y + SNAKE_FRAME_H - 1,
            SNAKE_FRAME_W, 1, SNAKE_COLOR_BORDER);
  fill_rect(LAYER_BG, SNAKE_FRAME_X, SNAKE_FRAME_Y, 1, SNAKE_FRAME_H,
            SNAKE_COLOR_BORDER);
  fill_rect(LAYER_BG, SNAKE_FRAME_X + SNAKE_FRAME_W - 1, SNAKE_FRAME_Y, 1,
            SNAKE_FRAME_H, SNAKE_COLOR_BORDER);
  cleanLayer(LAYER_SPRITE);
  for (int player = 0; player < SNAKE_MULTI_PLAYERS; player++) {
    const uint16_t *body = player == 0 ? snake_body1_sprite : snake_body2_sprite;
    const uint16_t *head = player == 0 ? snake_head1_sprite : snake_head2_sprite;
    for (int i = 1; i < multi_length[player]; i++)
      snake_draw_cell(multi_body[player][i], body);
    snake_draw_cell(multi_body[player][0], head);
  }
  snake_draw_cell(multi_apple, snake_apple_sprite);
  char score[8] = "";
  font3x5_append_number(score, (uint16_t)multi_score[0]);
  text_draw(LAYER_SPRITE, 1, 0, score, COLOR_WHITE, 1);
  score[0] = 0;
  font3x5_append_number(score, (uint16_t)multi_score[1]);
  text_draw(LAYER_SPRITE, 63 - font3x5_width(score), 0, score, COLOR_BLUE, 1);
}

static void snake_draw_all(void) {
  /* Fondo negro con el marco blanco del tablero. */
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  fill_rect(LAYER_BG, SNAKE_FRAME_X, SNAKE_FRAME_Y, SNAKE_FRAME_W, 1,
            SNAKE_COLOR_BORDER);
  fill_rect(LAYER_BG, SNAKE_FRAME_X, SNAKE_FRAME_Y + SNAKE_FRAME_H - 1,
            SNAKE_FRAME_W, 1, SNAKE_COLOR_BORDER);
  fill_rect(LAYER_BG, SNAKE_FRAME_X, SNAKE_FRAME_Y, 1, SNAKE_FRAME_H,
            SNAKE_COLOR_BORDER);
  fill_rect(LAYER_BG, SNAKE_FRAME_X + SNAKE_FRAME_W - 1, SNAKE_FRAME_Y, 1,
            SNAKE_FRAME_H, SNAKE_COLOR_BORDER);
  cleanLayer(LAYER_SPRITE);
  for (int i = 1; i < snake_length; i++)
    snake_draw_cell(snake_body[i], snake_body1_sprite);
  snake_draw_cell(snake_body[0], snake_head1_sprite);
  snake_draw_apple();
  snake_draw_score();
}

/* ------------------------------------------------------ funciones GameOps */

uint32_t snake_get_score(void) {
  return (uint32_t)snake_score;
}

void snake_set_controller_state(uint8_t nes_buttons, uint8_t ps2_buttons) {
  snake_nes_buttons = nes_buttons;
  snake_ps2_buttons = ps2_buttons;
}

void snake_init(GameMode mode) {
  snake_mode = mode;
  pantallas_evento(PANT_APAGAR);
  snake_nes_buttons = 0;
  snake_ps2_buttons = 0;
  if (snake_mode != SINGLE) {
    for (int player = 0; player < SNAKE_MULTI_PLAYERS; player++) {
      multi_length[player] = SNAKE_START_LENGTH;
      multi_dir[player] = player == 0 ? SNAKE_RIGHT : SNAKE_LEFT;
      multi_score[player] = 0;
      multi_alive[player] = 1;
      for (int i = 0; i < SNAKE_START_LENGTH; i++) {
        multi_body[player][i].x =
            player == 0 ? 7 - i : SNAKE_GRID_W - 8 + i;
        multi_body[player][i].y = SNAKE_GRID_H / 2;
      }
    }
    multi_step_ms = SNAKE_STEP_START_MS;
    multi_elapsed_ms = 0;
    snake_rng ^= (uint32_t)milliseconds();
    if (snake_rng == 0)
      snake_rng = 1;
    multi_place_apple();
    multi_moved = 0;
    multi_needs_full_render = 1;
    return;
  }
  snake_length = SNAKE_START_LENGTH;
  for (int i = 0; i < SNAKE_START_LENGTH; i++) {
    snake_body[i].x = SNAKE_GRID_W / 2;
    snake_body[i].y = (uint8_t)(SNAKE_GRID_H / 2 + i);
  }
  snake_dir = SNAKE_UP;
  snake_turn_count = 0;
  snake_score = 0;
  snake_step_ms = SNAKE_STEP_START_MS;
  snake_elapsed_ms = 0;
  snake_rng ^= (uint32_t)milliseconds(); /* otra manzana en cada partida */
  if (snake_rng == 0)
    snake_rng = 1; /* xorshift no sale nunca del cero */
  snake_place_apple();
  snake_moved = 0;
  snake_score_changed = 0;
  snake_needs_full_render = 1;
}

int snake_input(int key) {
  if (snake_mode != SINGLE) {
    if (key == BTN_START || key == BTN_A)
      return GAME_REQ_PAUSE;
    if (key == BTN_B)
      return GAME_EXIT_MODE;
    return GAME_OK;
  }
  switch (key) {
  case BTN_UP:
    snake_queue_turn(SNAKE_UP);
    break;
  case BTN_DOWN:
    snake_queue_turn(SNAKE_DOWN);
    break;
  case BTN_LEFT:
    snake_queue_turn(SNAKE_LEFT);
    break;
  case BTN_RIGHT:
    snake_queue_turn(SNAKE_RIGHT);
    break;
  case BTN_START: /* pausa; en la pausa, Start reanuda (main.c) */
    return GAME_REQ_PAUSE;
  case BTN_B: /* como en Pong: B vuelve al menu de modos */
    return GAME_EXIT_MODE;
  }
  return GAME_OK;
}

int snake_tick(void) {
  if (snake_mode != SINGLE) {
    multi_elapsed_ms += SNAKE_TICK_MS;
    if (multi_elapsed_ms < multi_step_ms)
      return GAME_OK;
    multi_elapsed_ms -= multi_step_ms;
    if (multi_tick()) {
      pantallas_evento(PANT_CARA_MUERTA);
      kubix_led_game_over();
      return GAME_REQ_OVER;
    }
    return GAME_DIRTY;
  }

  snake_elapsed_ms += SNAKE_TICK_MS;
  if (snake_elapsed_ms < snake_step_ms)
    return GAME_OK;
  snake_elapsed_ms -= snake_step_ms;

  if (snake_step()) {
    if (snake_score > snake_best)
      snake_best = snake_score;
    pantallas_evento(PANT_CARA_MUERTA);
    kubix_led_game_over();
    return GAME_REQ_OVER;
  }
  return GAME_DIRTY;
}

void snake_render(void) {
  if (snake_mode != SINGLE) {
    if (multi_needs_full_render) {
      multi_draw_all();
      multi_needs_full_render = 0;
      multi_moved = 0;
      return;
    }
    if (multi_moved) {
      multi_draw_all();
      multi_moved = 0;
    }
    return;
  }
  if (snake_needs_full_render) {
    snake_draw_all();
    snake_needs_full_render = 0;
    snake_moved = 0;
    return;
  }
  if (!snake_moved)
    return;
  snake_moved = 0;

  if (snake_erase_tail)
    fill_rect(LAYER_SPRITE, SNAKE_GRID_X + snake_old_tail.x * SNAKE_CELL,
              SNAKE_GRID_Y + snake_old_tail.y * SNAKE_CELL, SNAKE_CELL,
              SNAKE_CELL, TRANSPARENT);
  snake_draw_cell(snake_body[1], snake_body1_sprite);
  snake_draw_cell(snake_body[0], snake_head1_sprite);
  snake_draw_apple();
  if (snake_score_changed) { /* comio: cambio el puntaje */
    snake_draw_score();
    snake_score_changed = 0;
  }
}

void snake_mode_menu(void) {
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(snakeMenu);
}

void snake_pause(void) {
  /* La pausa limpia las dos capas: al volver se redibuja todo. */
  if (snake_mode != SINGLE)
    multi_needs_full_render = 1;
  else
    snake_needs_full_render = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(snakePause); /* A RESUME, B QUIT */
}

void snake_over(void) {
  char score[12] = "SCORE ";
  char best[12] = "BEST ";
  if (snake_mode != SINGLE) {
    char p1[8] = "P1 ";
    char p2[8] = "P2 ";
    font3x5_append_number(p1, (uint16_t)multi_score[0]);
    font3x5_append_number(p2, (uint16_t)multi_score[1]);
    cleanLayer(LAYER_BG);
    cleanLayer(LAYER_SPRITE);
    text_draw_centered(LAYER_SPRITE, 4, "GAME", SNAKE_COLOR_TITLE, 2);
    text_draw_centered(LAYER_SPRITE, 16, "OVER", SNAKE_COLOR_TITLE, 2);
    text_draw_centered(LAYER_SPRITE, 32, p1, COLOR_WHITE, 1);
    text_draw_centered(LAYER_SPRITE, 40, p2, 0x4AF, 1);
    text_draw_centered(LAYER_SPRITE, 50, "A AGAIN", SNAKE_COLOR_HINT, 1);
    text_draw_centered(LAYER_SPRITE, 57, "B MENU", SNAKE_COLOR_HINT, 1);
    return;
  }
  font3x5_append_number(score, (uint16_t)snake_score);
  font3x5_append_number(best, (uint16_t)snake_best);

  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  text_draw_centered(LAYER_SPRITE, 4, "GAME", SNAKE_COLOR_TITLE, 2);
  text_draw_centered(LAYER_SPRITE, 16, "OVER", SNAKE_COLOR_TITLE, 2);
  text_draw_centered(LAYER_SPRITE, 32, score, COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 40, best, SNAKE_COLOR_HINT, 1);
  text_draw_centered(LAYER_SPRITE, 50, "A AGAIN", SNAKE_COLOR_HINT, 1);
  text_draw_centered(LAYER_SPRITE, 57, "B MENU", SNAKE_COLOR_HINT, 1);
}
