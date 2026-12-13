#include "snake.h"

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
#define SNAKE_STEP_START_MS 140
#define SNAKE_STEP_MIN_MS 70
#define SNAKE_STEP_FASTER_MS 3 /* cuanto se acelera con cada manzana */

/* Colores RGB444 (los de los sprites de Snake de software_juegos). */
#define SNAKE_COLOR_BORDER COLOR_WHITE
#define SNAKE_COLOR_HEAD 0xFFB
#define SNAKE_COLOR_BODY 0x0F7
#define SNAKE_COLOR_APPLE 0xF10
#define SNAKE_COLOR_TITLE 0x8E4
#define SNAKE_COLOR_HINT 0x999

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
    snake_score_changed = 1;
    if (snake_step_ms > SNAKE_STEP_MIN_MS + SNAKE_STEP_FASTER_MS)
      snake_step_ms -= SNAKE_STEP_FASTER_MS;
    snake_place_apple();
  }
  return 0;
}

/* ---------------------------------------------------------------- dibujo */

static void snake_draw_cell(SnakeCell c, uint32_t color) {
  fill_rect(LAYER_SPRITE, SNAKE_GRID_X + c.x * SNAKE_CELL,
            SNAKE_GRID_Y + c.y * SNAKE_CELL, SNAKE_CELL, SNAKE_CELL, color);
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
    snake_draw_cell(snake_body[i], SNAKE_COLOR_BODY);
  snake_draw_cell(snake_body[0], SNAKE_COLOR_HEAD);
  snake_draw_cell(snake_apple, SNAKE_COLOR_APPLE);
  snake_draw_score();
}

/* ------------------------------------------------------ funciones GameOps */

uint32_t snake_get_score(void) {
  return (uint32_t)snake_score;
}

void snake_init(GameMode mode) {
  (void)mode; /* todos los modos se juegan como 1 PLAYER por ahora */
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
  snake_elapsed_ms += SNAKE_TICK_MS;
  if (snake_elapsed_ms < snake_step_ms)
    return GAME_OK;
  snake_elapsed_ms -= snake_step_ms;

  if (snake_step()) {
    if (snake_score > snake_best)
      snake_best = snake_score;
    return GAME_REQ_OVER;
  }
  return GAME_DIRTY;
}

void snake_render(void) {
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
    snake_draw_cell(snake_old_tail, TRANSPARENT);
  snake_draw_cell(snake_body[1], SNAKE_COLOR_BODY);
  snake_draw_cell(snake_body[0], SNAKE_COLOR_HEAD);
  snake_draw_cell(snake_apple, SNAKE_COLOR_APPLE);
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
  snake_needs_full_render = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(snakePause); /* A RESUME, B QUIT */
}

void snake_over(void) {
  char score[12] = "SCORE ";
  char best[12] = "BEST ";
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
