#include "snake.h"
#include "../include/M5STACK.h"
#include "../include/max7219.h"

/* Snake para la pantalla HUB75 de 64x64.
 *
 * 1 PLAYER: las direcciones llegan como eventos por snake_input.
 *
 * 2 PLAYER: dos serpientes en la misma pantalla, una contra la otra, por la
 * misma manzana. Pierde la que choca con su cuerpo o con el de la otra; si
 * chocan las dos en el mismo paso (por ejemplo cabeza con cabeza) es empate.
 * main.c pasa en cada tick el estado de los dos mandos (NES y teclado PS/2)
 * con snake_set_controller_state, como pong_set_controller_state, y cada
 * direccion que se presiona es un giro. Start y B siguen llegando por
 * snake_input.
 *
 * Pantallas auxiliares: la matriz MAX7219 muestra el largo y las manzanas
 * (1 PLAYER) o el marcador (2 PLAYER); la M5 hace una carita al comer y la
 * cara muerta al perder. El fin de partida de 1 PLAYER en la MAX7219 lo pone
 * main.c (game over o record). */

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
/* Largo maximo: el programa tiene poca RAM. Al llegar aqui la serpiente deja
 * de crecer, pero sigue sumando puntos. Con 2 jugadores cada serpiente usa la
 * mitad del arreglo (128 casillas): la RAM es la misma que con una. */
#define SNAKE_MAX_LENGTH 256
#define SNAKE_PLAYERS 2
#define SNAKE_START_LENGTH 4
#define SNAKE_TURN_QUEUE 2
#define SNAKE_STEP_START_MS 140
#define SNAKE_STEP_MIN_MS 70
#define SNAKE_STEP_FASTER_MS 3 /* cuanto se acelera con cada manzana */
/* Bits del estado de los mandos que llega por snake_set_controller_state
 * (orden del NES: A, B, Select, Start, arriba, abajo, izquierda, derecha). */
#define SNAKE_PAD_UP (1u << 4)
#define SNAKE_PAD_DOWN (1u << 5)
#define SNAKE_PAD_LEFT (1u << 6)
#define SNAKE_PAD_RIGHT (1u << 7)

/* Colores RGB444 (los de los sprites de Snake de software_juegos). El
 * jugador 2 es azul. */
#define SNAKE_COLOR_BORDER COLOR_WHITE
#define SNAKE_COLOR_APPLE 0xF10
#define SNAKE_COLOR_TITLE 0x8E4
#define SNAKE_COLOR_HINT 0x999
static const uint16_t snake_head_color[SNAKE_PLAYERS] = {0xFFB, 0xBEF};
static const uint16_t snake_body_color[SNAKE_PLAYERS] = {0x0F7, 0x29F};

/* Ordenadas de a pares para que la opuesta de d sea d ^ 1. */
enum { SNAKE_UP, SNAKE_DOWN, SNAKE_LEFT, SNAKE_RIGHT };

typedef struct {
  uint8_t x, y;
} SnakeCell;

typedef struct {
  SnakeCell *body; /* body[0]: la cabeza; apunta dentro de snake_cells */
  int max_length;
  int length;
  int dir;
  int turns[SNAKE_TURN_QUEUE];
  int turn_count;
  int score;
  uint8_t pad; /* estado anterior del mando (2 jugadores) */
  /* Lo que snake_render tiene que dibujar. */
  int erase_tail;
  SnakeCell old_tail;
} Snake;

static SnakeCell snake_cells[SNAKE_MAX_LENGTH];
static Snake snakes[SNAKE_PLAYERS];
static int snake_players; /* 1 o 2 */
static int snake_winner;  /* al terminar con 2 jugadores: 0 empate, 1 o 2 */
static SnakeCell snake_apple;
static int snake_best; /* record de 1 PLAYER */
static int snake_step_ms;
static int snake_elapsed_ms;
static uint32_t snake_rng = 0x2545F491;

/* Lo que snake_render tiene que dibujar. */
static int snake_needs_full_render;
static int snake_moved;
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

/* 1 si c esta en el cuerpo de alguna serpiente. */
static int snake_on_body(SnakeCell c) {
  for (int p = 0; p < snake_players; p++)
    for (int i = 0; i < snakes[p].length; i++)
      if (snake_same(snakes[p].body[i], c))
        return 1;
  return 0;
}

/* Pone la manzana en una casilla libre al azar. Sin el residuo (% necesita
 * division y el procesador no la tiene): se toman 5 bits por coordenada y se
 * repite si caen fuera del tablero (31x28 de 32x32: sale al primer intento
 * el 85% de las veces). Las serpientes ocupan a lo sumo 256 de las 868
 * casillas, asi que tampoco se repite mucho por caer encima de ellas. */
#define SNAKE_RANDOM_MASK 31 /* 5 bits: 0..31, cubre SNAKE_GRID_W y _H */
static void snake_place_apple(void) {
  SnakeCell c;
  do {
    c.x = (uint8_t)(snake_random() & SNAKE_RANDOM_MASK);
    c.y = (uint8_t)(snake_random() & SNAKE_RANDOM_MASK);
  } while (c.x >= SNAKE_GRID_W || c.y >= SNAKE_GRID_H || snake_on_body(c));
  snake_apple = c;
}

/* Guarda hasta dos giros para que dos toques rapidos no se pierdan.
 * Se descartan los repetidos y los que darian media vuelta. */
static void snake_queue_turn(Snake *s, int d) {
  int last = s->turn_count ? s->turns[s->turn_count - 1] : s->dir;
  if (s->turn_count == SNAKE_TURN_QUEUE || d == last || d == (last ^ 1))
    return;
  s->turns[s->turn_count++] = d;
}

static SnakeCell snake_next_head(const Snake *s) {
  SnakeCell c = s->body[0];
  switch (s->dir) {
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

/* Mueve una serpiente una casilla. Devuelve 1 si comio la manzana. */
static int snake_move(Snake *s) {
  if (s->turn_count) {
    s->dir = s->turns[0];
    s->turns[0] = s->turns[1];
    s->turn_count--;
  }
  SnakeCell head = snake_next_head(s);
  int ate = snake_same(head, snake_apple);

  /* Al comer, la cola se queda donde estaba y la serpiente crece. */
  int grow = ate && s->length < s->max_length;
  s->old_tail = s->body[s->length - 1];
  s->erase_tail = !grow;
  if (grow)
    s->length++;
  for (int i = s->length - 1; i > 0; i--)
    s->body[i] = s->body[i - 1];
  s->body[0] = head;
  return ate;
}

/* 1 si la cabeza de s choca con un cuerpo (el suyo sin la cabeza, o todo el
 * de la otra serpiente). Se mira despues de mover las dos: la cabeza si
 * puede entrar a la casilla que acaba de dejar una cola. */
static int snake_crashed(const Snake *s) {
  for (int p = 0; p < snake_players; p++) {
    const Snake *o = &snakes[p];
    for (int i = o == s ? 1 : 0; i < o->length; i++)
      if (snake_same(o->body[i], s->body[0]))
        return 1;
  }
  return 0;
}

/* Avanza un paso. Devuelve 1 si la partida termina. */
static int snake_step(void) {
  int ate[SNAKE_PLAYERS] = {0, 0}, crashed[SNAKE_PLAYERS] = {0, 0};
  for (int p = 0; p < snake_players; p++)
    ate[p] = snake_move(&snakes[p]);
  snake_moved = 1;

  for (int p = 0; p < snake_players; p++)
    crashed[p] = snake_crashed(&snakes[p]);
  if (crashed[0] || crashed[1]) {
    snake_winner = crashed[0] == crashed[1] ? 0 : crashed[0] ? 2 : 1;
    return 1;
  }

  for (int p = 0; p < snake_players; p++)
    if (ate[p]) {
      snakes[p].score++;
      snake_score_changed = 1;
      if (snake_step_ms > SNAKE_STEP_MIN_MS + SNAKE_STEP_FASTER_MS)
        snake_step_ms -= SNAKE_STEP_FASTER_MS;
      snake_place_apple();
      if (snake_players == 2)
        max7219_show_score((unsigned)snakes[0].score, (unsigned)snakes[1].score);
      else
        kubix_led_snake_apple((unsigned)snakes[0].length,
                              (unsigned)snakes[0].score);
      pantallas_evento(PANT_CARITA);
    }
  return 0;
}

/* Fin de la partida en las pantallas auxiliares. Con 2 PLAYER la MAX7219
 * muestra quien gano aqui (main.c no lo sabe); con 1 PLAYER lo hace main.c. */
static void snake_aux_over(void) {
  if (snake_players == 2 && snake_winner) {
    kubix_led_win();
    pantallas_evento(PANT_COPA);
    return;
  }
  if (snake_players == 2)
    kubix_led_game_over(); /* empate */
  pantallas_evento(PANT_CARA_MUERTA);
}

/* Pone la serpiente p al empezar: vertical, en la columna x, con la cabeza en
 * la fila y. Mirando hacia arriba el cuerpo va hacia abajo, y al reves. */
static void snake_start(int p, int x, int y, int dir, int max_length) {
  Snake *s = &snakes[p];
  s->body = &snake_cells[p ? SNAKE_MAX_LENGTH / 2 : 0];
  s->max_length = max_length;
  s->length = SNAKE_START_LENGTH;
  for (int i = 0; i < SNAKE_START_LENGTH; i++) {
    s->body[i].x = (uint8_t)x;
    s->body[i].y = (uint8_t)(dir == SNAKE_UP ? y + i : y - i);
  }
  s->dir = dir;
  s->turn_count = 0;
  s->score = 0;
  s->pad = 0xFF; /* lo que se tenia presionado al empezar no cuenta */
  s->erase_tail = 0;
}

/* ---------------------------------------------------------------- dibujo */

static void snake_draw_cell(SnakeCell c, uint32_t color) {
  fill_rect(LAYER_SPRITE, SNAKE_GRID_X + c.x * SNAKE_CELL,
            SNAKE_GRID_Y + c.y * SNAKE_CELL, SNAKE_CELL, SNAKE_CELL, color);
}

/* Franja de arriba. 1 PLAYER: puntaje a la izquierda y record a la derecha.
 * 2 jugadores: el puntaje de cada uno con su color, el 1 a la izquierda. */
static void snake_draw_score(void) {
  char left[6] = "";
  char right[9] = "HI ";
  uint32_t left_color = COLOR_WHITE, right_color = SNAKE_COLOR_HINT;
  font3x5_append_number(left, (uint16_t)snakes[0].score);
  if (snake_players == 2) {
    right[0] = 0;
    font3x5_append_number(right, (uint16_t)snakes[1].score);
    left_color = snake_body_color[0];
    right_color = snake_body_color[1];
  } else {
    font3x5_append_number(right, (uint16_t)snake_best);
  }
  fill_rect(LAYER_SPRITE, 0, 0, 64, FONT3X5_H, TRANSPARENT);
  text_draw(LAYER_SPRITE, 1, 0, left, left_color, 1);
  text_draw(LAYER_SPRITE, 63 - font3x5_width(right), 0, right, right_color, 1);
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
  for (int p = 0; p < snake_players; p++) {
    const Snake *s = &snakes[p];
    for (int i = 1; i < s->length; i++)
      snake_draw_cell(s->body[i], snake_body_color[p]);
    snake_draw_cell(s->body[0], snake_head_color[p]);
  }
  snake_draw_cell(snake_apple, SNAKE_COLOR_APPLE);
  snake_draw_score();
}

/* ------------------------------------------------------ funciones GameOps */

void snake_init(GameMode mode) {
  snake_players = mode == SINGLE ? 1 : 2;
  if (snake_players == 1) {
    snake_start(0, SNAKE_GRID_W / 2, SNAKE_GRID_H / 2, SNAKE_UP,
                SNAKE_MAX_LENGTH);
  } else {
    /* Una en cada tercio del tablero, en sentidos contrarios. */
    snake_start(0, SNAKE_GRID_W / 3, SNAKE_GRID_H / 2, SNAKE_UP,
                SNAKE_MAX_LENGTH / 2);
    snake_start(1, SNAKE_GRID_W - 1 - SNAKE_GRID_W / 3, SNAKE_GRID_H / 2 - 1,
                SNAKE_DOWN, SNAKE_MAX_LENGTH / 2);
  }
  snake_winner = 0;
  snake_step_ms = SNAKE_STEP_START_MS;
  snake_elapsed_ms = 0;
  snake_rng ^= (uint32_t)milliseconds(); /* otra manzana en cada partida */
  if (snake_rng == 0)
    snake_rng = 1; /* xorshift no sale nunca del cero */
  snake_place_apple();
  snake_moved = 0;
  snake_score_changed = 0;
  snake_needs_full_render = 1;

  kubix_led_snake_start(SNAKE_START_LENGTH, 0);
  if (snake_players == 2)
    max7219_show_score(0, 0);
}

/* Puntaje de 1 PLAYER, para la tabla de records de main.c. */
uint32_t snake_get_score(void) { return (uint32_t)snakes[0].score; }

/* main.c pasa el mejor puntaje guardado (EEPROM) para el "HI" de arriba. */
void snake_set_best(uint32_t best) {
  snake_best = best > 9999 ? 9999 : (int)best;
}

int snake_input(int key) {
  if (key == BTN_START) /* pausa; en la pausa, Start reanuda (main.c) */
    return GAME_REQ_PAUSE;
  if (key == BTN_B) /* como en Pong: B vuelve al menu de modos */
    return GAME_EXIT_MODE;
  if (snake_players == 2) /* los giros llegan por snake_set_controller_state */
    return GAME_OK;
  switch (key) {
  case BTN_UP:
    snake_queue_turn(&snakes[0], SNAKE_UP);
    break;
  case BTN_DOWN:
    snake_queue_turn(&snakes[0], SNAKE_DOWN);
    break;
  case BTN_LEFT:
    snake_queue_turn(&snakes[0], SNAKE_LEFT);
    break;
  case BTN_RIGHT:
    snake_queue_turn(&snakes[0], SNAKE_RIGHT);
    break;
  }
  return GAME_OK;
}

/* 2 jugadores: main.c la llama en cada tick, antes de snake_tick, con los
 * botones mantenidos de cada mando (1 = presionado, bits SNAKE_PAD_*). Cada
 * direccion que se acaba de presionar es un giro de esa serpiente. */
void snake_set_controller_state(uint8_t p1, uint8_t p2) {
  static const uint8_t pad_bit[4] = {SNAKE_PAD_UP, SNAKE_PAD_DOWN,
                                     SNAKE_PAD_LEFT, SNAKE_PAD_RIGHT};
  uint8_t now[SNAKE_PLAYERS] = {p1, p2};
  if (snake_players != 2)
    return;
  for (int p = 0; p < SNAKE_PLAYERS; p++) {
    Snake *s = &snakes[p];
    uint8_t pressed = now[p] & (uint8_t)~s->pad;
    s->pad = now[p];
    for (int d = SNAKE_UP; d <= SNAKE_RIGHT; d++)
      if (pressed & pad_bit[d])
        snake_queue_turn(s, d);
  }
}

int snake_tick(void) {
  snake_elapsed_ms += SNAKE_TICK_MS;
  if (snake_elapsed_ms < snake_step_ms)
    return GAME_OK;
  snake_elapsed_ms -= snake_step_ms;

  if (snake_step()) {
    if (snake_players == 1 && snakes[0].score > snake_best)
      snake_best = snakes[0].score;
    snake_aux_over();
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

  /* Primero se borran las colas: una cabeza puede haber entrado a la casilla
   * que dejo la cola de la otra serpiente. */
  for (int p = 0; p < snake_players; p++)
    if (snakes[p].erase_tail)
      snake_draw_cell(snakes[p].old_tail, TRANSPARENT);
  for (int p = 0; p < snake_players; p++) {
    snake_draw_cell(snakes[p].body[1], snake_body_color[p]);
    snake_draw_cell(snakes[p].body[0], snake_head_color[p]);
  }
  snake_draw_cell(snake_apple, SNAKE_COLOR_APPLE);
  if (snake_score_changed) { /* alguien comio: cambio el puntaje */
    snake_draw_score();
    snake_score_changed = 0;
  }
}

/* draw_bg_image pinta toda la capa de fondo: no hace falta limpiarla antes. */
void snake_mode_menu(void) {
  cleanLayer(LAYER_SPRITE);
  draw_bg_image(&snakeMenu);
}

void snake_pause(void) {
  /* La pausa limpia las dos capas: al volver se redibuja todo. */
  snake_needs_full_render = 1;
  for (int p = 0; p < SNAKE_PLAYERS; p++)
    snakes[p].pad = 0xFF; /* lo presionado para reanudar no cuenta */
  cleanLayer(LAYER_SPRITE);
  draw_bg_image(&snakePause); /* A RESUME, B QUIT */
}

/* Una linea de texto centrada de la pantalla de fin. */
typedef struct {
  int y;
  uint32_t color;
  const char *text;
} SnakeLine;

void snake_over(void) {
  char first[12] = "SCORE ", second[12] = "BEST ";
  SnakeLine big[2], small[4];
  int nbig = 0, nsmall = 0;

  if (snake_players == 2) {
    /* Quien gano con su color, y el puntaje de cada uno. */
    first[0] = 'P', first[1] = '1', first[2] = ' ', first[3] = 0;
    second[0] = 'P', second[1] = '2', second[2] = ' ', second[3] = 0;
    font3x5_append_number(first, (uint16_t)snakes[0].score);
    font3x5_append_number(second, (uint16_t)snakes[1].score);
    if (snake_winner) {
      uint32_t color = snake_body_color[snake_winner - 1];
      big[nbig++] = (SnakeLine){4, color, snake_winner == 1 ? "P1" : "P2"};
      big[nbig++] = (SnakeLine){16, color, "WINS"};
    } else {
      big[nbig++] = (SnakeLine){10, SNAKE_COLOR_TITLE, "DRAW"};
    }
    small[nsmall++] = (SnakeLine){32, snake_body_color[0], first};
    small[nsmall++] = (SnakeLine){40, snake_body_color[1], second};
  } else {
    font3x5_append_number(first, (uint16_t)snakes[0].score);
    font3x5_append_number(second, (uint16_t)snake_best);
    big[nbig++] = (SnakeLine){4, SNAKE_COLOR_TITLE, "GAME"};
    big[nbig++] = (SnakeLine){16, SNAKE_COLOR_TITLE, "OVER"};
    small[nsmall++] = (SnakeLine){32, COLOR_WHITE, first};
    small[nsmall++] = (SnakeLine){40, SNAKE_COLOR_HINT, second};
  }
  small[nsmall++] = (SnakeLine){50, SNAKE_COLOR_HINT, "A AGAIN"};
  small[nsmall++] = (SnakeLine){57, SNAKE_COLOR_HINT, "B MENU"};

  /* En lazos: text_draw es inline y asi el codigo de dibujar letras queda
   * una vez por tamano y no una vez por linea (con -O3 eran 4,5 KB mas). */
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  for (int i = 0; i < nbig; i++)
    text_draw_centered(LAYER_SPRITE, big[i].y, big[i].text, big[i].color, 2);
  for (int i = 0; i < nsmall; i++)
    text_draw_centered(LAYER_SPRITE, small[i].y, small[i].text, small[i].color,
                       1);
}
