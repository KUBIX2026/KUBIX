/* Pantallas auxiliares (las mismas de test/test_max7219.h y de las pruebas
 * que estaban en este main):
 *   - MAX7219 (include/max7219.h): matriz de 8x32 con los datos del juego.
 *   - M5Stack Chain RGB (include/M5STACK.c): animaciones de 8x8 por UART.
 *   - EEPROM AT24C256 (include/i2_eeprom.h): guarda los puntajes.
 * Se definen antes de incluir los juegos para que la implementacion del
 * MAX7219 quede en este archivo aunque los juegos incluyan su .h primero. */
#define KUBIX_MAX7219_IMPLEMENTATION
#define SCORES_USE_EEPROM

#include "assets.c"
#include "assets.h"
#include "menu_assets.h"
#include "games/tetris.c"
#include "games/pong.c"
#include "games/pong.h"
#include "games/roadFigthers.c"
#include "games/roadFigthers.h"
#include "games/snake.c"
#include "games/snake.h"
#include "games/spaceInvaders.c"
#include "games/spaceInvaders.h"
#include "include/hub75.h"
#include "include/text.h"
#include "include/M5STACK.c"
#include "include/max7219.h"
#include <stdint.h>

#ifdef SCORES_USE_EEPROM
#include "include/i2_eeprom.h"
#endif

/* Reloj: la version de cycles() de LIBFEMTORV32 que se compila con el
 * config.mk actual (cycles_32.c) toma el tamano del contador de un registro
 * que KUBIX no tiene; lee 84 bits, suma vueltas de 2^20 que no existen y
 * milliseconds() vuelve a ~0 a los 159 s: los juegos y la M5 se congelan.
 * El contador de la CPU es de 64 bits, asi que se lee completo aqui. Al estar
 * definida en este archivo, el enlazador ya no toma cycles_32.o de la
 * libreria (no se cambia ni el config.mk ni la memoria). */
uint64_t cycles(void) {
  uint32_t hi, lo, hi2;
  do {
    asm volatile("rdcycleh %0" : "=r"(hi));
    asm volatile("rdcycle %0" : "=r"(lo));
    asm volatile("rdcycleh %0" : "=r"(hi2));
  } while (hi != hi2);
  return ((uint64_t)hi << 32) | lo;
}

#define SCORE_TOP_N 5
#define SCORE_NAME_LEN 3
#define SCORE_GAME_COUNT 3
#define SCORE_MAX 99999u /* 5 cifras en la pantalla de puntajes */
#define SCORE_EEPROM_MAGIC 0x53u
#define SCORE_EEPROM_VERSION 1u
#define SCORE_EEPROM_BASE 0x0000u
#define SCORE_EEPROM_HEADER_SIZE 2u
#define SCORE_EEPROM_ENTRY_SIZE 8u
#define SCORE_EEPROM_GAME_SIZE (SCORE_TOP_N * SCORE_EEPROM_ENTRY_SIZE)
#define SCORE_I2C_CLK_HZ 27000000u /* reloj de la CPU en la Tang Nano 9K */

enum {
  SCORE_GAME_TETRIS = 0,
  SCORE_GAME_SNAKE = 1,
  SCORE_GAME_SPACE_INVADERS = 2
};

typedef struct {
  char name[SCORE_NAME_LEN];
  uint32_t score;
} ScoreEntry;

static ScoreEntry score_table[SCORE_GAME_COUNT][SCORE_TOP_N];
static uint8_t scores_ready = 0;
static uint8_t score_eeprom_ok = 0;     /* la EEPROM respondio al arrancar */
static uint8_t score_header_ok = 0;     /* la EEPROM ya tiene la cabecera */
static uint8_t showing_scores = 0;
static uint8_t entering_score_name = 0;
static uint8_t score_name_cursor = 0;
static char pending_score_name[SCORE_NAME_LEN];
static uint32_t pending_score_value = 0;
static int pending_score_game = -1;
static uint8_t tetris_new_score = 0;
static uint8_t tetris_restart_prompt = 0;

extern int8_t gameIndex;
extern GameMode selectedMode;

static int score_game_id(int game) {
  switch (game) {
  case TETRIS:
    return SCORE_GAME_TETRIS;
  case SNAKE:
    return SCORE_GAME_SNAKE;
  case SPACE_INVADERS:
    return SCORE_GAME_SPACE_INVADERS;
  default:
    return -1;
  }
}

static void score_set_empty(void) {
  for (int game = 0; game < SCORE_GAME_COUNT; game++)
    for (int row = 0; row < SCORE_TOP_N; row++) {
      score_table[game][row].name[0] = '-';
      score_table[game][row].name[1] = '-';
      score_table[game][row].name[2] = '-';
      score_table[game][row].score = 0;
    }
}

#ifdef SCORES_USE_EEPROM
/* Direccion de la primera entrada de cada juego (sin multiplicar). */
static const uint16_t score_eeprom_game_base[SCORE_GAME_COUNT] = {
    SCORE_EEPROM_BASE + SCORE_EEPROM_HEADER_SIZE,
    SCORE_EEPROM_BASE + SCORE_EEPROM_HEADER_SIZE + SCORE_EEPROM_GAME_SIZE,
    SCORE_EEPROM_BASE + SCORE_EEPROM_HEADER_SIZE + 2 * SCORE_EEPROM_GAME_SIZE};

static void score_encode_entry(const ScoreEntry *entry, uint8_t bytes[8]) {
  bytes[0] = (uint8_t)entry->name[0];
  bytes[1] = (uint8_t)entry->name[1];
  bytes[2] = (uint8_t)entry->name[2];
  bytes[3] = (uint8_t)(entry->score >> 24);
  bytes[4] = (uint8_t)(entry->score >> 16);
  bytes[5] = (uint8_t)(entry->score >> 8);
  bytes[6] = (uint8_t)entry->score;
  bytes[7] = 0;
}

/* Un nombre solo puede tener letras o '-' (una EEPROM nueva trae 0xFF). */
static int score_valid_char(uint8_t c) {
  return c == '-' || (c >= 'A' && c <= 'Z');
}

static void score_decode_entry(ScoreEntry *entry, const uint8_t bytes[8]) {
  uint32_t score = ((uint32_t)bytes[3] << 24) | ((uint32_t)bytes[4] << 16) |
                   ((uint32_t)bytes[5] << 8) | (uint32_t)bytes[6];
  if (!score_valid_char(bytes[0]) || !score_valid_char(bytes[1]) ||
      !score_valid_char(bytes[2]) || score > SCORE_MAX)
    return; /* entrada danada: se queda vacia */
  entry->name[0] = (char)bytes[0];
  entry->name[1] = (char)bytes[1];
  entry->name[2] = (char)bytes[2];
  entry->score = score;
}
#endif

static void score_load(void) {
  score_set_empty();
  score_eeprom_ok = 0;
  score_header_ok = 0;
#ifdef SCORES_USE_EEPROM
  uint8_t header[2];
  if (i2c_init(SCORE_I2C_CLK_HZ) == HW_I2C_OK &&
      eeprom_read_block(SCORE_EEPROM_BASE, header, sizeof(header)) ==
          HW_I2C_OK) {
    score_eeprom_ok = 1;
    score_header_ok = header[0] == SCORE_EEPROM_MAGIC &&
                      header[1] == SCORE_EEPROM_VERSION;
    if (score_header_ok) {
      uint8_t bytes[SCORE_EEPROM_ENTRY_SIZE];
      for (int game = 0; game < SCORE_GAME_COUNT; game++) {
        uint16_t addr = score_eeprom_game_base[game];
        for (int row = 0; row < SCORE_TOP_N; row++) {
          if (eeprom_read_block(addr, bytes, sizeof(bytes)) == HW_I2C_OK)
            score_decode_entry(&score_table[game][row], bytes);
          addr += SCORE_EEPROM_ENTRY_SIZE;
        }
      }
    }
  }
#endif
  scores_ready = 1;
}

/* Guarda solo la tabla del juego que cambio, desde la fila nueva hacia abajo
 * (la EEPROM se escribe byte a byte y cada byte tarda unos ms). La cabecera
 * se escribe al final, una sola vez, cuando la EEPROM todavia no la tiene. */
static void score_save(int game, int first_row) {
#ifdef SCORES_USE_EEPROM
  if (!score_eeprom_ok)
    return;
  uint8_t bytes[SCORE_EEPROM_ENTRY_SIZE];
  int first = score_header_ok ? first_row : 0;
  uint16_t addr = score_eeprom_game_base[game];
  for (int row = 0; row < SCORE_TOP_N; row++) {
    if (row >= first) {
      score_encode_entry(&score_table[game][row], bytes);
      if (eeprom_write_block(addr, bytes, sizeof(bytes)) != HW_I2C_OK)
        return;
    }
    addr += SCORE_EEPROM_ENTRY_SIZE;
  }
  if (!score_header_ok) {
    /* Sin cabecera las otras tablas tampoco estan: se escriben vacias. */
    for (int other = 0; other < SCORE_GAME_COUNT; other++) {
      if (other == game)
        continue;
      addr = score_eeprom_game_base[other];
      for (int row = 0; row < SCORE_TOP_N; row++) {
        score_encode_entry(&score_table[other][row], bytes);
        if (eeprom_write_block(addr, bytes, sizeof(bytes)) != HW_I2C_OK)
          return;
        addr += SCORE_EEPROM_ENTRY_SIZE;
      }
    }
    uint8_t header[2] = {SCORE_EEPROM_MAGIC, SCORE_EEPROM_VERSION};
    if (eeprom_write_block(SCORE_EEPROM_BASE, header, sizeof(header)) ==
        HW_I2C_OK)
      score_header_ok = 1;
  }
#else
  (void)game;
  (void)first_row;
#endif
}

static int score_qualifies(int game, uint32_t score) {
  if (game < 0 || game >= SCORE_GAME_COUNT)
    return 0;
  return score > score_table[game][SCORE_TOP_N - 1].score;
}

static void score_submit(int game, const char name[SCORE_NAME_LEN],
                         uint32_t score) {
  if (game < 0 || game >= SCORE_GAME_COUNT)
    return;
  int row = SCORE_TOP_N - 1;
  while (row > 0 && score_table[game][row - 1].score < score) {
    score_table[game][row] = score_table[game][row - 1];
    row--;
  }
  for (int i = 0; i < SCORE_NAME_LEN; i++)
    score_table[game][row].name[i] = name[i];
  score_table[game][row].score = score;
  score_save(game, row);
}

static void score_append_fixed_number(char *text, uint32_t value) {
  static const uint32_t powers[5] = {10000, 1000, 100, 10, 1};
  if (value > SCORE_MAX)
    value = SCORE_MAX;
  for (int i = 0; i < 5; i++) {
    char digit = '0';
    while (value >= powers[i]) {
      value -= powers[i];
      digit++;
    }
    *text++ = digit;
  }
  *text = 0;
}

/* Pantalla de puntajes: fondo negro y los 5 mejores ("AAA 00000"). */
static void draw_score_screen(void) {
  int game = score_game_id(gameIndex);
  char line[11];
  const int first_x = (64 - (9 * (FONT3X5_W + 1) - 1)) / 2;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  if (game < 0)
    return;
  int y = 5;
  for (int row = 0; row < SCORE_TOP_N; row++, y += 11) {
    line[0] = score_table[game][row].name[0];
    line[1] = score_table[game][row].name[1];
    line[2] = score_table[game][row].name[2];
    line[3] = ' ';
    score_append_fixed_number(&line[4], score_table[game][row].score);
    text_draw(LAYER_SPRITE, first_x, y, line, COLOR_WHITE, 1);
    int dash_x = first_x;
    for (int i = 0; i < SCORE_NAME_LEN; i++, dash_x += FONT3X5_W + 1)
      if (line[i] == '-')
        fill_rect(LAYER_SPRITE, dash_x, y + 2, 3, 1, COLOR_WHITE);
  }
}

static void draw_score_name_entry(void) {
  char line[4] = {pending_score_name[0], pending_score_name[1],
                  pending_score_name[2], 0};
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  text_draw_centered(LAYER_SPRITE, 8, "NAME", COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 27, line, COLOR_WHITE, 2);
  int name_x = (64 - font3x5_width(line) * 2) / 2;
  fill_rect(LAYER_SPRITE, name_x + (score_name_cursor << 3), 40, 6, 2,
            COLOR_WHITE);
  text_draw_centered(LAYER_SPRITE, 50, "A OK B CANCEL", COLOR_WHITE, 1);
}

static int game_score_value(int game, uint32_t *score) {
  switch (game) {
  case TETRIS:
    *score = tetris_get_score();
    return 1;
  case SNAKE:
    *score = snake_get_score();
    return 1;
  case SPACE_INVADERS:
    *score = si_get_score();
    return 1;
  default:
    return 0;
  }
}

static void prepare_game_score(void) {
  uint32_t score = 0;
  int game = score_game_id(gameIndex);
  pending_score_game = -1;
  entering_score_name = 0;
  tetris_new_score = 0;
  if (selectedMode != SINGLE || game < 0 ||
      !game_score_value(gameIndex, &score) || !score_qualifies(game, score))
    return;
  pending_score_game = game;
  pending_score_value = score > SCORE_MAX ? SCORE_MAX : score;
  pending_score_name[0] = 'A';
  pending_score_name[1] = 'A';
  pending_score_name[2] = 'A';
  score_name_cursor = 0;
  entering_score_name = 1;
}

#define GAMES_COUNT 6
#define BTN_COUNT 8
#define QSIZE 16
#define GAME_TICK_MS 20
#define TETRIS_TICK_MS 20
#define HELD_REPEAT_MS 40

int bg_menu = 0;
static uint8_t game_inited = 0;

static const GameOps games[GAMES_COUNT] = {
    [ROADF] = {roadF_init, roadF_input, 0, roadF_render, roadF_mode_menu, 0, 0},
    [TETRIS] = {tetris_init, tetris_input, tetris_tick, tetris_render,
                 tetris_mode_menu, tetris_pause, tetris_game_over},
    [BREAKOUT] = {0, 0, 0, 0, 0, 0, 0},
    [SNAKE] = {snake_init, snake_input, snake_tick, snake_render,
               snake_mode_menu, snake_pause, snake_over},
    [SPACE_INVADERS] = {si_init, si_input, si_tick, si_render, si_mode_menu,
                        si_pause, si_over},
    [PONG] = {pong_init, pong_input, pong_tick, pong_render, pong_mode_menu,
              pong_pause, pong_game_over},
};

int8_t gameIndex = 0;
int8_t modeIndex = 0;
GameMode selectedMode = SINGLE;
uint8_t dirty = 1;

static volatile uint8_t key_queue[QSIZE];
static volatile uint8_t q_head = 0;
static volatile uint8_t q_tail = 0;
/* Ultimo estado de cada mando (1 = presionado). 2 PLAYER: NES = jugador 1,
 * teclado PS/2 = jugador 2, igual que en Pong. */
static volatile uint8_t nes_controller_state = 0;
static volatile uint8_t ps2_controller_state = 0;

/* Bits de NES_DATA y PS2_DATA: A, B, Select, Start, Up, Down, Left, Right. */
static const uint8_t bit_to_key[BTN_COUNT] = {
    BTN_A, BTN_B, BTN_SELECT, BTN_START, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT};

// Encola una tecla si hay sitio en la cola (descarta si esta llena).
static void key_push(uint8_t key) {
  uint8_t next = (q_head + 1) & (QSIZE - 1);
  if (next != q_tail) {
    key_queue[q_head] = key;
    q_head = next;
  }
}

// Cada pulsacion nueva (flanco de subida) es un evento. Asi un toque es una
// sola tecla aunque el teclado PS/2 repita el aviso mientras se mantiene.
static void enqueue_rising(uint8_t cur, uint8_t *prev) {
  uint8_t rising = cur & (uint8_t)~*prev;
  *prev = cur;

  for (int i = 0; i < BTN_COUNT; i++) {
    if ((rising & (1u << i)) && bit_to_key[i])
      key_push(bit_to_key[i]);
  }
}

// Repite las direcciones presionadas (bits 4..7).
static void enqueue_held(uint8_t cur) {
  for (int i = 4; i < BTN_COUNT; i++) {
    if ((cur & (1u << i)) && bit_to_key[i])
      key_push(bit_to_key[i]);
  }
}

/* El NES avisa cuando cambian sus botones y el teclado PS/2 al presionar y
 * luego cada cierto tiempo mientras se mantiene. Leer el registro apaga el
 * aviso, por eso solo se leen aqui. */
void __attribute__((interrupt)) isr(void) {
  static uint8_t prev_nes = 0;
  static uint8_t prev_ps2 = 0;

  uint8_t nes = (uint8_t)(*(volatile uint32_t *)NES_DATA & 0xFF);
  nes_controller_state = nes;
  enqueue_rising(nes, &prev_nes);

  uint8_t ps2 = (uint8_t)(*(volatile uint32_t *)PS2_DATA & 0xFF);
  ps2_controller_state = ps2;
  enqueue_rising(ps2, &prev_ps2);
}

static int key_pop(void) {
  if (q_tail == q_head)
    return 0;
  int key = key_queue[q_tail];
  q_tail = (q_tail + 1) & (QSIZE - 1);
  return key;
}

/* Dentro del juego las direcciones mantenidas se repiten cada 40 ms con el
 * estado que guarda la interrupcion. Solo se repite lo que ya estaba
 * presionado en la muestra anterior: un toque corto da una sola tecla. */
static void poll_held(void) {
  static uint64_t next_repeat_ms = 0;
  static uint8_t last_held = 0;
  if (screen != GAME) {
    last_held = 0;
    return;
  }

  uint64_t now = milliseconds();
  if (now < next_repeat_ms)
    return;
  next_repeat_ms = now + HELD_REPEAT_MS;
  uint8_t held = (uint8_t)((nes_controller_state | ps2_controller_state) & 0xF0);
  enqueue_held(held & last_held);
  last_held = held;
}

static const uint16_t *menu_asset_for(int index) {
  switch (index) {
  case TETRIS: return MenuTetris;
  case ROADF: return MenuRoadFighter;
  case PONG: return PongPlaying;
  default: return underCostruction;
  }
}

/* --------------------- pantallas auxiliares (MAX y M5) -------------------- */
static uint32_t aux_tetris_score = 0;

/* Menus: la MAX7219 muestra KUBIX y la M5 se apaga. */
static void aux_menu(void) {
  kubix_led_menu();
  pantallas_evento(PANT_APAGAR);
}

/* Partida nueva. Snake y Space Invaders arrancan su MAX7219 en su init; para
 * Tetris lo hace main con el puntaje que ya publica tetris_get_score(). */
static void aux_game_start(void) {
  pantallas_evento(PANT_APAGAR);
  if (gameIndex == TETRIS) {
    aux_tetris_score = 0;
    kubix_led_tetris_start(0);
  }
}

static void aux_game_tick(void) {
  if (gameIndex == TETRIS) {
    uint32_t score = tetris_get_score();
    if (score != aux_tetris_score) {
      aux_tetris_score = score;
      kubix_led_tetris_score(score);
    }
  }
}

/* Fin de partida: record (copa) o game over. Si el juego ya puso su final
 * (Snake de 2 jugadores: ganador o empate) kubix_led_game_over no lo cambia. */
static void aux_game_over(void) {
  if (entering_score_name) {
    max7219_show_event(MAX7219_EVT_RECORD, (uint32_t)milliseconds(), 0);
    pantallas_evento(PANT_COPA);
  } else {
    kubix_led_game_over();
  }
}

static void enter_screen(enum SCREEN next) {
  clearLayers();
  enum SCREEN prev = screen;
  screen = next;
  bg_menu = 0;
  dirty = 1;

  if ((next == WATING || next == GAMES_MENU || next == MODE_SELECTOR) &&
      (prev == GAME || prev == PAUSE || prev == GAME_OVER))
    aux_menu();

  if (next == GAME && !game_inited) {
    if (gameIndex == SNAKE)
      snake_set_best(score_table[SCORE_GAME_SNAKE][0].score);
    if (gameIndex >= 0 && gameIndex < GAMES_COUNT && games[gameIndex].init) {
      games[gameIndex].init(selectedMode);
    }
    game_inited = 1;
    aux_game_start();
  }
}

static void apply_game_status(int status) {
  switch (status) {
  case GAME_EXIT_MODE:
    game_inited = 0;
    enter_screen(MODE_SELECTOR);
    break;
  case GAME_REQ_PAUSE:
    enter_screen(PAUSE);
    break;
  case GAME_REQ_OVER:
    if (gameIndex == TETRIS)
      tetris_restart_prompt = 0;
    prepare_game_score();
    aux_game_over();
    game_inited = 0;
    enter_screen(GAME_OVER);
    break;
  case GAME_DIRTY:
    dirty = 1;
    break;
  case GAME_OK:
  default:
    break;
  }
}

void update_index_pos(void) {
  const int selector_x = 18;
  const int selector_y = 18;
  const int selector_w = 28;
  const int selector_h = 28;
  static int8_t old_sel_x = 18;
  static int8_t old_sel_y = 18;

  if (gameIndex < 0)
    gameIndex = 0;
  if (gameIndex >= GAMES_COUNT)
    gameIndex = GAMES_COUNT - 1;

  move_sprite(old_sel_x, old_sel_y, selector_x, selector_y, selector_w,
              selector_h, selector28x28);
  old_sel_x = selector_x;
  old_sel_y = selector_y;
}

static void open_scores(void) {
  if (score_game_id(gameIndex) >= 0) {
    showing_scores = 1;
    dirty = 1;
  }
}

static void handle_key(int key) {
  switch (screen) {
  case WATING:
    if (key == BTN_A) {
      enter_screen(GAMES_MENU);
    }
    break;

  case GAMES_MENU:
    switch (key) {
    case BTN_RIGHT:
      if (++gameIndex >= GAMES_COUNT)
        gameIndex = 0;
      cleanLayer(LAYER_BG);
      dirty = 1;
      break;
    case BTN_LEFT:
      if (--gameIndex < 0)
        gameIndex = GAMES_COUNT - 1;
      cleanLayer(LAYER_BG);
      dirty = 1;
      break;
    case BTN_B:
      enter_screen(WATING);
      break;
    case BTN_A:
      modeIndex = 0;
      game_inited = 0;
      enter_screen(MODE_SELECTOR);
      break;
    }
    break;

  case MODE_SELECTOR:
    if (showing_scores) {
      if (key == BTN_B || key == BTN_SELECT || key == BTN_START) {
        showing_scores = 0;
        clearLayers();
        bg_menu = 0;
        dirty = 1;
      }
      break;
    }
    switch (key) {
    case BTN_UP:
      if (--modeIndex < 0)
        modeIndex = NUM_MODES - 1;
      dirty = 1;
      break;
    case BTN_DOWN:
      if (++modeIndex >= NUM_MODES)
        modeIndex = 0;
      dirty = 1;
      break;
    case BTN_SELECT: /* puntajes del juego (Start tambien, como antes) */
    case BTN_START:
      open_scores();
      break;
    case BTN_A:
      selectedMode = (GameMode)modeIndex;
      game_inited = 0;
      enter_screen(GAME);
      break;
    case BTN_B:
      enter_screen(GAMES_MENU);
      break;
    }
    break;

  case GAME:
    if (gameIndex >= 0 && gameIndex < GAMES_COUNT && games[gameIndex].input) {
      int res = games[gameIndex].input(key);
      dirty = 1;
      apply_game_status(res);
    } else if (key == BTN_B) {
      game_inited = 0;
      enter_screen(MODE_SELECTOR);
    }
    break;

  case PAUSE:
    switch (key) {
    case BTN_A:
    case BTN_START: /* Start tambien reanuda */
      enter_screen(GAME);
      break;
    case BTN_B:
      game_inited = 0;
      enter_screen(GAMES_MENU);
      break;
    }
    break;

  case GAME_OVER:
    if (entering_score_name) {
      if (key == BTN_UP) {
        pending_score_name[score_name_cursor]++;
        if (pending_score_name[score_name_cursor] > 'Z')
          pending_score_name[score_name_cursor] = 'A';
        dirty = 1;
      } else if (key == BTN_DOWN) {
        if (pending_score_name[score_name_cursor] <= 'A')
          pending_score_name[score_name_cursor] = 'Z';
        else
          pending_score_name[score_name_cursor]--;
        dirty = 1;
      } else if (key == BTN_LEFT) {
        if (score_name_cursor > 0)
          score_name_cursor--;
        dirty = 1;
      } else if (key == BTN_RIGHT) {
        if (score_name_cursor + 1 < SCORE_NAME_LEN)
          score_name_cursor++;
        dirty = 1;
      } else if (key == BTN_A) {
        score_submit(pending_score_game, pending_score_name,
                     pending_score_value);
        entering_score_name = 0;
        tetris_new_score = pending_score_game == SCORE_GAME_TETRIS;
        pending_score_game = -1;
        dirty = 1;
      } else if (key == BTN_B) {
        entering_score_name = 0;
        dirty = 1;
      }
      break;
    }
    switch (key) {
    case BTN_A:
      if (gameIndex == TETRIS && !tetris_restart_prompt) {
        tetris_restart_prompt = 1;
        dirty = 1;
        break;
      }
      game_inited = 0;
      tetris_new_score = 0;
      tetris_restart_prompt = 0;
      enter_screen(GAME);
      break;
    case BTN_B:
      game_inited = 0;
      tetris_new_score = 0;
      tetris_restart_prompt = 0;
      enter_screen(MODE_SELECTOR);
      break;
    }
    break;

  default:
    break;
  }
}

static void handle_time(void) {
  static uint64_t next_ms = 0;

  if (screen != GAME || gameIndex < 0 || gameIndex >= GAMES_COUNT ||
      !games[gameIndex].tick)
    return;

  uint64_t now = milliseconds();
  if (now < next_ms)
    return;
  next_ms = now + (gameIndex == TETRIS ? TETRIS_TICK_MS : GAME_TICK_MS);

  /* 2 PLAYER: cada juego lee los dos mandos en cada tick, como Pong. */
  if (selectedMode != SINGLE) {
    uint8_t nes = nes_controller_state;
    uint8_t ps2 = ps2_controller_state;
    switch (gameIndex) {
    case PONG:
      pong_set_controller_state(nes, ps2);
      break;
    case SNAKE:
      snake_set_controller_state(nes, ps2);
      break;
    case SPACE_INVADERS:
      si_set_controller_state(nes, ps2);
      break;
    }
  }

  dirty = 1;
  apply_game_status(games[gameIndex].tick());
  if (screen == GAME)
    aux_game_tick();
}

void render(void) {
  if (!dirty)
    return;

  switch (screen) {
  case WATING:
    draw_background(waitingScreen);
    break;

  case GAMES_MENU: {
    int item_w = 26;
    int step_x = 28;
    int item_center_x = gameIndex * step_x + item_w / 2;
    int menu_x = 32 - item_center_x;

    draw_asset(LAYER_BG, menu_x, 20, 166, 26, LateralMenuGamer166x26);
    update_index_pos();
    break;
  }

  case MODE_SELECTOR: {
    if (showing_scores) {
      draw_score_screen();
      break;
    }
    /* Filas de 1 PLAYER y 2 PLAYER; el texto de Tetris esta 4 px mas arriba. */
    static const int8_t mode_row_y[NUM_MODES] = {32, 41};
    static const int8_t tetris_row_y[NUM_MODES] = {28, 37};
    const int8_t *rows = gameIndex == TETRIS ? tetris_row_y : mode_row_y;
    static int8_t old_arrow_y = 32;

    if (bg_menu == 0) {
      if (games[gameIndex].draw_mode_bg) {
        games[gameIndex].draw_mode_bg();
      } else {
        cleanLayer(LAYER_BG);
        draw_background(menu_asset_for(gameIndex));
      }
      old_arrow_y = rows[modeIndex];
      bg_menu = 1;
    }

    move_sprite(5, old_arrow_y, 5, rows[modeIndex], 3, 5, selectArrow);
    old_arrow_y = rows[modeIndex];
    break;
  }

  case GAME:
    if (gameIndex >= 0 && gameIndex < GAMES_COUNT && games[gameIndex].render) {
      games[gameIndex].render();
    }
    break;

  case PAUSE:
    if (gameIndex >= 0 && gameIndex < GAMES_COUNT &&
        games[gameIndex].draw_pause) {
      games[gameIndex].draw_pause();
    }
    break;

  case GAME_OVER:
    if (entering_score_name) {
      draw_score_name_entry();
    } else if (tetris_restart_prompt && gameIndex == TETRIS) {
      /* Keep the finished board visible and place the restart prompt over it. */
      tetris_render();
      draw_asset(LAYER_SPRITE, 14, 20, 36, 25, PressAtoRestart);
    } else {
      if (gameIndex >= 0 && gameIndex < GAMES_COUNT &&
          games[gameIndex].draw_over) {
        games[gameIndex].draw_over();
      }
      if (tetris_new_score && gameIndex == TETRIS)
        text_draw_centered(LAYER_SPRITE, 6, "NEW", COLOR_YELLOW, 1);
    }
    break;

  default:
    break;
  }
  dirty = 0;
}

int main(void) {
  if (!scores_ready)
    score_load(); /* antes de las interrupciones: la EEPROM tarda un poco */
  kubix_led_init();

  asm volatile("csrw mtvec, %0" ::"r"(isr));
  asm volatile("csrsi mstatus, 8");

  clearLayers();
  render();

  for (;;) {
    poll_held();
    int key = key_pop();
    if (key)
      handle_key(key);
    handle_time();
    render();
    kubix_led_service();
    pantallas_tick();
  }
}
