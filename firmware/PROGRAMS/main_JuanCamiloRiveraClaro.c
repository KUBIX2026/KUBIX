/* main_JuanCamiloRiveraClaro.c: el main del equipo mas los perifericos:
 * matriz MAX7219, pantallas M5Stack, teclado y mouse PS/2, puntajes de los
 * seis juegos en EEPROM, Breakout y Road Fighter.
 * Compilar y grabar:  make main_JuanCamiloRiveraClaro.prog */
#include "assets.c"
#include "assets.h"
#include "menu_assets.h"
#include "include/kubix_botones.h"
#include "games/breakout.c"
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
#include <stdint.h>
#include "include/M5STACK.c"
#define KUBIX_MAX7219_IMPLEMENTATION
#include "include/max7219.h"
#include "ps2_mouse.h"

/* Los puntajes se guardan en la EEPROM. */
#define SCORES_USE_EEPROM 1

/* Audio I2S (Equipo I): driver, sonidos y efectos. efectos.c va despues de
 * los juegos porque lee sus contadores (puntaje, rebotes, eventos). */
#include "include/i2s/i2s.c"
#include "include/i2s/hal_sonido.c"
#include "include/i2s/sonidos.c"
#include "include/i2s/efectos.c"

#ifdef SCORES_USE_EEPROM
#include "include/i2_eeprom.h"
#endif

#define SCORE_TOP_N 5
#define SCORE_NAME_LEN 3
#define SCORE_GAME_COUNT 6
#define SCORE_EEPROM_MAGIC 0x53u
#define SCORE_EEPROM_VERSION 2u
#define SCORE_EEPROM_BASE 0x0000u
#define SCORE_EEPROM_HEADER_SIZE 2u
#define SCORE_EEPROM_ENTRY_SIZE 8u

enum {
  SCORE_GAME_TETRIS = 0,
  SCORE_GAME_SNAKE = 1,
  SCORE_GAME_SPACE_INVADERS = 2,
  SCORE_GAME_ROADF = 3,
  SCORE_GAME_BREAKOUT = 4,
  SCORE_GAME_PONG = 5
};

/* Road Fighter se gana con menos tiempo: se guarda al reves. */
#define ROADF_BASE 100000u

typedef struct {
  char name[SCORE_NAME_LEN];
  uint32_t score;
} ScoreEntry;

static ScoreEntry score_table[SCORE_GAME_COUNT][SCORE_TOP_N];
static uint8_t scores_ready = 0;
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
  case ROADF:
    return SCORE_GAME_ROADF;
  case BREAKOUT:
    return SCORE_GAME_BREAKOUT;
  case PONG:
    return SCORE_GAME_PONG;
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

static uint32_t score_eeprom_offset(int game, int row) {
  return SCORE_EEPROM_BASE + SCORE_EEPROM_HEADER_SIZE +
         ((uint32_t)game * SCORE_TOP_N + (uint32_t)row) *
             SCORE_EEPROM_ENTRY_SIZE;
}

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

static void score_decode_entry(ScoreEntry *entry, const uint8_t bytes[8]) {
  entry->name[0] = (char)bytes[0];
  entry->name[1] = (char)bytes[1];
  entry->name[2] = (char)bytes[2];
  entry->score = ((uint32_t)bytes[3] << 24) |
                 ((uint32_t)bytes[4] << 16) |
                 ((uint32_t)bytes[5] << 8) | (uint32_t)bytes[6];
}

static void score_load(void) {
  score_set_empty();
#ifdef SCORES_USE_EEPROM
  uint8_t header[2];
  if (i2c_init(27000000u) == HW_I2C_OK &&
      eeprom_read_block(SCORE_EEPROM_BASE, header, sizeof(header)) == HW_I2C_OK &&
      header[0] == SCORE_EEPROM_MAGIC && header[1] == SCORE_EEPROM_VERSION) {
    uint8_t bytes[8];
    for (int game = 0; game < SCORE_GAME_COUNT; game++)
      for (int row = 0; row < SCORE_TOP_N; row++)
        if (eeprom_read_block((uint16_t)score_eeprom_offset(game, row),
                              bytes, sizeof(bytes)) == HW_I2C_OK)
          score_decode_entry(&score_table[game][row], bytes);
  }
#endif
  scores_ready = 1;
}

static void score_save(void) {
#ifdef SCORES_USE_EEPROM
  uint8_t header[2] = {SCORE_EEPROM_MAGIC, SCORE_EEPROM_VERSION};
  uint8_t bytes[8];
  for (int game = 0; game < SCORE_GAME_COUNT; game++)
    for (int row = 0; row < SCORE_TOP_N; row++) {
      score_encode_entry(&score_table[game][row], bytes);
      if (eeprom_write_block((uint16_t)score_eeprom_offset(game, row), bytes,
                             sizeof(bytes)) != HW_I2C_OK)
        return;
    }
  /* La marca va al final: si se corta la luz a medias, no queda basura. */
  eeprom_write_block(SCORE_EEPROM_BASE, header, sizeof(header));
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
  if (row == 0)
    kubix_led_record();
  score_save();
}

static void score_append_fixed_number(char *text, uint32_t value) {
  static const uint32_t powers[5] = {10000, 1000, 100, 10, 1};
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

static void draw_score_screen(void) {
  int game = score_game_id(gameIndex);
  char line[11];
  const int first_x = (64 - (9 * (FONT3X5_W + 1) - 1)) / 2;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  if (game < 0)
    return;
  for (int row = 0; row < SCORE_TOP_N; row++) {
    int y = 5 + row * 11;
    line[0] = score_table[game][row].name[0];
    line[1] = score_table[game][row].name[1];
    line[2] = score_table[game][row].name[2];
    line[3] = ' ';
    uint32_t value = score_table[game][row].score;
    if (game == SCORE_GAME_ROADF && value)
      value = ROADF_BASE - value; /* segundos */
    score_append_fixed_number(&line[4], value);
    text_draw(LAYER_SPRITE, first_x, y, line, COLOR_WHITE, 1);
    for (int i = 0; i < SCORE_NAME_LEN; i++)
      if (line[i] == '-')
        fill_rect(LAYER_SPRITE, first_x + i * (FONT3X5_W + 1), y + 2, 3, 1,
                  COLOR_WHITE);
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
  fill_rect(LAYER_SPRITE, name_x + score_name_cursor * 8, 40, 6, 2,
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
  case ROADF:
    if (!rf.finished)
      return 0;
    *score = ROADF_BASE - (rf.elapsed_ms + 500u) / 1000u;
    return 1;
  case BREAKOUT:
    *score = (uint32_t)bk.score;
    return 1;
  case PONG:
    *score = (uint32_t)left_score;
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
  pending_score_value = score;
  pending_score_name[0] = 'A';
  pending_score_name[1] = 'A';
  pending_score_name[2] = 'A';
  score_name_cursor = 0;
  entering_score_name = 1;
}

#define GAMES_COUNT 6
#define MENU_GAME_COUNT 6
#define BTN_COUNT 8
#define QSIZE 16
#define GAME_TICK_MS 20
#define TETRIS_TICK_MS 20

int bg_menu = 0;
static uint8_t game_inited = 0;

static const GameOps games[GAMES_COUNT] = {
    [ROADF] = {roadF_init, roadF_input, roadF_tick, roadF_render,
               roadF_mode_menu, roadF_pause, roadF_over},
    [TETRIS] = {tetris_init, tetris_input, tetris_tick, tetris_render,
                 tetris_mode_menu, tetris_pause, tetris_game_over},
    [BREAKOUT] = {breakout_init, breakout_input, breakout_tick, breakout_render,
                  breakout_mode_menu, breakout_pause, breakout_over},
    [SNAKE] = {snake_init, snake_input, snake_tick, snake_render,
               snake_mode_menu, snake_pause, snake_over},
    [SPACE_INVADERS] = {si_init, si_input, si_tick, si_render, si_mode_menu,
                        si_pause, si_over},
    [PONG] = {pong_init, pong_input, pong_tick, pong_render, pong_mode_menu,
              pong_pause, pong_game_over},
};

int8_t gameIndex = TETRIS;
int8_t modeIndex = 0;

static const int8_t menu_games[MENU_GAME_COUNT] = {
    ROADF, TETRIS, BREAKOUT, SNAKE, SPACE_INVADERS, PONG};

static int menu_game_position(int game) {
  for (int i = 0; i < MENU_GAME_COUNT; i++)
    if (menu_games[i] == game)
      return i;
  return -1;
}

static int menu_next_game(int game, int direction) {
  int position = menu_game_position(game);
  position = (position + direction + MENU_GAME_COUNT) % MENU_GAME_COUNT;
  return menu_games[position];
}
GameMode selectedMode = SINGLE;
uint8_t dirty = 1;

static volatile uint8_t key_queue[QSIZE];
static volatile uint8_t q_head = 0;
static volatile uint8_t q_tail = 0;

static const uint8_t bit_to_key[BTN_COUNT] = {
    BTN_A, BTN_B, 0, BTN_START, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT};

// Encola una tecla si hay sitio en la cola (descarta si esta llena).
static void key_push(uint8_t key) {
  uint8_t next = (q_head + 1) & (QSIZE - 1);
  if (next != q_tail) {
    key_queue[q_head] = key;
    q_head = next;
  }
}

// Los botones de accion siguen siendo eventos por flanco: una pulsacion de A,
// B o Start no debe repetirse mientras se mantiene la tecla.
static void enqueue_rising(uint8_t cur, uint8_t *prev) {
  uint8_t rising = cur & (uint8_t)~*prev;
  *prev = cur;

  for (int i = 0; i < BTN_COUNT; i++) {
    if ((rising & (1u << i)) && bit_to_key[i])
      key_push(bit_to_key[i]);
  }
}

// Las direcciones se repiten mientras siguen presionadas. El periferico NES
// genera una interrupcion periodica por lectura, por lo que esto implementa
// el mismo auto-repeat que el teclado PS/2 de KUBIX sin cambiar GameOps.
static void enqueue_held(uint8_t cur) {
  const uint8_t held_mask = (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7);
  for (int i = 4; i < BTN_COUNT; i++) {
    if ((cur & held_mask & (1u << i)) && bit_to_key[i])
      key_push(bit_to_key[i]);
  }
}

/* Deja el estado de los controles donde lo leen los juegos. */
static void repartir_controles(uint8_t nes, uint8_t ps2) {
  pad_nes = nes;
  pad_ps2 = ps2;
  pong_set_controller_state(nes, ps2);
  tetris_set_controller_state(nes, ps2);
}

static void encolar(uint8_t botones) {
  for (int i = 0; i < BTN_COUNT; i++)
    if ((botones & (1u << i)) && bit_to_key[i])
      key_push(bit_to_key[i]);
}

/* Hay que leer cada periferico que interrumpe: si no, la CPU se queda
 * atendiendo la misma interrupcion. */
void __attribute__((interrupt)) isr(void) {
  static uint8_t prev = 0;
  uint8_t nes_buttons = (uint8_t)(IO_IN(NES_DATA) & 0xFF);
  uint8_t ps2_buttons = (uint8_t)(IO_IN(PS2_DATA) & 0xFF);

  repartir_controles(nes_buttons, ps2_buttons);
  enqueue_rising(nes_buttons, &prev);
  /* En Tetris y Pong de dos jugadores el teclado es solo del segundo. */
  if (!(screen == GAME && selectedMode != SINGLE &&
        (gameIndex == TETRIS || gameIndex == PONG)))
    encolar(ps2_buttons);
  if (ps2_mouse_interrupt_pending())
    encolar(ps2_mouse_read_event());
}

static int key_pop(void) {
  if (q_tail == q_head)
    return 0;
  int key = key_queue[q_tail];
  q_tail = (q_tail + 1) & (QSIZE - 1);
  return key;
}

/* Poll held directions in firmware instead of changing the NES RTL. */
static void poll_held(void) {
  static uint64_t next_repeat_ms = 0;
  if (screen != GAME)
    return;

  uint64_t now = milliseconds();
  if (now < next_repeat_ms)
    return;
  next_repeat_ms = now + 40;
  uint8_t nes_buttons = (uint8_t)(IO_IN(NES_DATA) & 0xFF);
  uint8_t ps2_buttons = (uint8_t)(IO_IN(PS2_DATA) & 0xFF);
  repartir_controles(nes_buttons, ps2_buttons);
  enqueue_held(nes_buttons);
}

#include "include/kubix_leds.h"

static const uint16_t *menu_asset_for(int index) {
  switch (index) {
  case TETRIS: return MenuTetris;
  case ROADF: return MenuRoadFighter;
  case PONG: return PongPlaying;
  default: return underCostruction;
  }
}

/* Rebuild the lateral strip without Road Fighter and Breakout. */
static void draw_available_games_menu(int selected_position) {
  static const uint8_t source_slot[MENU_GAME_COUNT] = {0, 1, 2, 3, 4, 5};
  const int source_width = 166;
  const int slot_width = 26;
  const int slot_step = 28;
  const int menu_x = 32 - (selected_position * slot_step + slot_width / 2);

  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  for (int item = 0; item < MENU_GAME_COUNT; item++) {
    int source_x = source_slot[item] * slot_step;
    int destination_x = menu_x + item * slot_step;
    for (int y = 0; y < 26; y++)
      for (int x = 0; x < slot_width; x++)
        hub75_draw_pixel(LAYER_BG, (uint8_t)(destination_x + x),
                         (uint8_t)(20 + y),
                         LateralMenuGamer166x26[y * source_width + source_x + x]);
  }
}

static void enter_screen(enum SCREEN next) {
  clearLayers();
  screen = next;
  bg_menu = 0;
  dirty = 1;

  if (next == GAME && !game_inited) {
    if (gameIndex >= 0 && gameIndex < GAMES_COUNT && games[gameIndex].init) {
      games[gameIndex].init(selectedMode);
    }
    efecto_inicio_juego(gameIndex);
    extras_start(gameIndex);
    game_inited = 1;
  }
}

static void apply_game_status(int status) {
  switch (status) {
  case GAME_EXIT_MODE:
    game_inited = 0;
    enter_screen(MODE_SELECTOR);
    break;
  case GAME_REQ_PAUSE:
    efecto_pausa();
    enter_screen(PAUSE);
    break;
  case GAME_REQ_OVER:
    efecto_fin_juego(gameIndex);
    extras_over(gameIndex);
    if (gameIndex == TETRIS)
      tetris_restart_prompt = 0;
    prepare_game_score();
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

  if (menu_game_position(gameIndex) < 0)
    gameIndex = TETRIS;

  move_sprite(old_sel_x, old_sel_y, selector_x, selector_y, selector_w,
              selector_h, selector28x28);
  old_sel_x = selector_x;
  old_sel_y = selector_y;
}

static void handle_key(int key) {
  efecto_tecla(screen, key);
  switch (screen) {
  case WATING:
    if (key == BTN_A) {
      enter_screen(GAMES_MENU);
    }
    break;

  case GAMES_MENU:
    switch (key) {
    case BTN_RIGHT:
      gameIndex = menu_next_game(gameIndex, 1);
      cleanLayer(LAYER_BG);
      dirty = 1;
      break;
    case BTN_LEFT:
      gameIndex = menu_next_game(gameIndex, -1);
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
      if (key == BTN_B || key == BTN_START) {
        showing_scores = 0;
        clearLayers();
        bg_menu = 0;
        dirty = 1;
      }
      break;
    }
    switch (key) {
    case BTN_UP:
      modeIndex = (modeIndex + NUM_MODES - 1) % NUM_MODES;
      dirty = 1;
      break;
    case BTN_DOWN:
      modeIndex = (modeIndex + 1) % NUM_MODES;
      dirty = 1;
      break;
    case BTN_START:
      if (score_game_id(gameIndex) >= 0) {
        showing_scores = 1;
        dirty = 1;
      }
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

  dirty = 1;
  uint8_t nes_buttons = (uint8_t)(IO_IN(NES_DATA) & 0xFF);
  uint8_t ps2_buttons = (uint8_t)(IO_IN(PS2_DATA) & 0xFF);
  repartir_controles(nes_buttons, ps2_buttons);
  int status = games[gameIndex].tick();
  efecto_tras_tick(gameIndex);
  extras_tick(gameIndex);
  apply_game_status(status);
}

void render(void) {
  if (!dirty)
    return;

  switch (screen) {
  case WATING:
    draw_background(waitingScreen);
    break;

  case GAMES_MENU: {
    draw_available_games_menu(menu_game_position(gameIndex));
    update_index_pos();
    break;
  }

  case MODE_SELECTOR: {
    if (showing_scores) {
      draw_score_screen();
      break;
    }
    /* Todos los menus usan las mismas filas que Pong. */
    const int mode_row_y[NUM_MODES] = {32, 41, 50};
    static int8_t old_arrow_y = 32;

    if (bg_menu == 0) {
      if (games[gameIndex].draw_mode_bg) {
        games[gameIndex].draw_mode_bg();
      } else {
        cleanLayer(LAYER_BG);
        draw_background(menu_asset_for(gameIndex));
      }
      old_arrow_y = mode_row_y[modeIndex];
      bg_menu = 1;
    }

    move_sprite(5, old_arrow_y, 5, mode_row_y[modeIndex], 3, 5, selectArrow);
    old_arrow_y = mode_row_y[modeIndex];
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
  ps2_mouse_init(); /* antes de habilitar interrupciones */
  asm volatile("csrw mtvec, %0" ::"r"(isr));
  asm volatile("csrsi mstatus, 8");
  sonido_iniciar();
  max7219_init();
  kubix_led_init();

  if (!scores_ready)
    score_load();
  clearLayers();
  render();

  static uint32_t next_dbg = 0;
  for (;;) {
    audio_servicio(); /* FIFO del I2S llena (64 ms por delante) */
    poll_held();
    int key = key_pop();
    if (key) {
      handle_key(key);
    } else {
      handle_time();
    }
    render();
    pantallas_tick();
    kubix_led_service();
    audio_servicio(); /* otra vez: render() puede tardar */
  }
}
