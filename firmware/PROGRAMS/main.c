#include "assets.c"
#include "assets.h"
#include "menu_assets.h"
#include "include/sound.h"
#include <stdint.h>
/* Botones que siguen presionados (NES o teclado), para los juegos que los leen. */
static uint8_t pad_held(void);
#include "games/breakout.c"
#include "games/spaceInvaders.c"
#include "games/pong.c"
#include "games/pong.h"
#include "games/roadFigthers.c"
#include "games/roadFigthers.h"
#include "games/snake.c"
#include "games/snake.h"
#include "games/tetris.c"
#include "include/M5STACK.c"
#include "include/hub75.h"
#define KUBIX_MAX7219_IMPLEMENTATION
#include "include/max7219.h"
#include "tetris_assets.h"
#include <stdint.h>

#include "include/i2_eeprom.h"
#include "ps2_mouse.h"

#define GAMES_COUNT 6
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

int8_t gameIndex = 0;
int8_t modeIndex = 0;
GameMode selectedMode = SINGLE;
uint8_t dirty = 1;

static volatile uint8_t key_queue[QSIZE];
static volatile uint8_t q_head = 0;
static volatile uint8_t q_tail = 0;
static volatile uint8_t nes_controller_state = 0;
static volatile uint8_t ps2_controller_state = 0;

static uint8_t pad_held(void) {
  return nes_controller_state | ps2_controller_state;
}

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

// Encola las teclas con flanco de subida (pulsacion nueva). Para el NES, cuyo
// core solo avisa cuando el estado cambia.
static void enqueue_rising(uint8_t cur, uint8_t *prev) {
  uint8_t rising = cur & ~*prev;
  *prev = cur;

  for (int i = 0; i < BTN_COUNT; i++) {
    if ((rising & (1u << i)) && bit_to_key[i]) {
      key_push(bit_to_key[i]);
    }
  }
}

// Encola todas las teclas presentes en cada aviso (no solo el flanco). Para el
// PS/2: el core avisa al presionar y luego repite periodicamente (cada
// REPEAT_CYCLES) mientras se mantiene pulsado -> auto-repeat por hardware. El
// break llega con cur = 0, asi que no encola nada. REPEAT_CYCLES esta ajustado
// para que un toque corto no alcance la 1a repeticion (toque = 1 input).
static void enqueue_held(uint8_t cur, uint8_t *prev) {
  *prev = cur;
  for (int i = 0; i < BTN_COUNT; i++) {
    if ((cur & (1u << i)) && bit_to_key[i]) {
      key_push(bit_to_key[i]);
    }
  }
}

// El mouse entrega un byte por paquete con el mismo mapa de botones que el
// teclado: X+ -> derecha, X- -> izquierda, Y+ -> arriba, Y- -> abajo, clic
// izquierdo -> A, clic derecho -> B. Encola cada evento del paquete (no hay
// nivel sostenido como en el teclado; cada paquete es un aviso puntual).
static void enqueue_mouse(uint8_t cur) {
  for (int i = 0; i < BTN_COUNT; i++) {
    if ((cur & (1u << i)) && bit_to_key[i]) {
      key_push(bit_to_key[i]);
    }
  }
}

void __attribute__((interrupt)) isr(void) {
  static uint8_t prev_nes = 0;
  static uint8_t prev_ps2 = 0;

  uint8_t nes = (uint8_t)(*(volatile uint32_t *)NES_DATA & 0xFF);
  if (nes != prev_nes)
    nes_controller_state = nes;
  enqueue_rising(nes, &prev_nes);

  uint8_t ps2 = (uint8_t)(*(volatile uint32_t *)PS2_DATA & 0xFF);
  if (ps2 != prev_ps2)
    ps2_controller_state = ps2;
  /* Tetris de dos jugadores: el teclado es solo del jugador 2 (poll_p2). */
  if (screen == GAME && gameIndex == TETRIS && selectedMode == MULTI)
    prev_ps2 = ps2;
  else
    enqueue_held(ps2, &prev_ps2);

  // Mouse PS/2 (0x0044): el pendiente en +0x14 queda activo hasta leer +0x10.
  // Leer el byte de evento reconoce la interrupcion. Mapea igual que el teclado.
  if (ps2_mouse_interrupt_pending()) {
    uint8_t mouse = ps2_mouse_read_event();
    enqueue_mouse(mouse);
  }
}

static int key_pop(void) {
  if (q_tail == q_head)
    return 0;
  int key = key_queue[q_tail];
  q_tail = (q_tail + 1) & (QSIZE - 1);
  return key;
}

#include "include/kubix_extras.h"

static uint8_t show_top; /* tabla de puntajes del juego elegido */
/* Solo Pong y Tetris tienen dos jugadores; los demas muestran 1 PLAYER. */
#define MODOS_VISIBLES ((gameIndex == PONG || gameIndex == TETRIS) ? 2 : 1)

/* Jugador 2 de Tetris con el teclado. */
static void poll_p2(void) {
  static uint8_t prev;
  static uint64_t next_ms;
  if (screen != GAME || gameIndex != TETRIS || selectedMode != MULTI)
    return;
  uint8_t cur = ps2_controller_state;
  uint8_t pressed = cur & (uint8_t)~prev;
  prev = cur;
  uint64_t now = milliseconds();
  if (now >= next_ms) { /* las direcciones se repiten */
    next_ms = now + 120;
    pressed |= cur & 0xF0;
  }
  for (int i = 0; i < BTN_COUNT; i++)
    if ((pressed & (1u << i)) && bit_to_key[i])
      tetris_input_p2(bit_to_key[i]);
}

static const uint16_t *menu_asset_for(int index) {
  switch (index) {
  case TETRIS:
    return MenuTetris;
  case ROADF:
    return MenuRoadFighter;
  case PONG:
    return PongPlaying;
  default:
    return underCostruction;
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
    sound_play(SFX_PAUSE);
    enter_screen(PAUSE);
    break;
  case GAME_REQ_OVER:
    extras_over(gameIndex);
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
      gameIndex = (gameIndex + 1) % GAMES_COUNT;
      cleanLayer(LAYER_BG);
      dirty = 1;
      break;
    case BTN_LEFT:
      gameIndex = (gameIndex + GAMES_COUNT - 1) % GAMES_COUNT;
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
    if (show_top) {
      if (key == BTN_A || key == BTN_B || key == BTN_SELECT) {
        show_top = 0;
        clearLayers();
        bg_menu = 0;
        dirty = 1;
      }
      break;
    }
    switch (key) {
    case BTN_SELECT: /* puntajes de este juego */
      show_top = 1;
      dirty = 1;
      break;
    case BTN_UP:
      modeIndex = (modeIndex + MODOS_VISIBLES - 1) % MODOS_VISIBLES;
      dirty = 1;
      break;
    case BTN_DOWN:
      modeIndex = (modeIndex + 1) % MODOS_VISIBLES;
      dirty = 1;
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
    if (key == BTN_START) { /* Start pausa en todos los juegos */
      apply_game_status(GAME_REQ_PAUSE);
    } else if (gameIndex >= 0 && gameIndex < GAMES_COUNT &&
               games[gameIndex].input) {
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
    case BTN_START:
      enter_screen(GAME);
      break;
    case BTN_B:
      game_inited = 0;
      enter_screen(GAMES_MENU);
      break;
    }
    break;

  case GAME_OVER:
    switch (key) {
    case BTN_A:
      game_inited = 0;
      enter_screen(GAME);
      break;
    case BTN_B:
      game_inited = 0;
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

  if (gameIndex == PONG && selectedMode != SINGLE) {
    pong_set_controller_state(nes_controller_state, ps2_controller_state);
  }

  dirty = 1;
  int status = games[gameIndex].tick();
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
    int item_w = 26;
    int step_x = 28;
    int item_center_x = gameIndex * step_x + item_w / 2;
    int menu_x = 32 - item_center_x;

    draw_asset(LAYER_BG, menu_x, 20, 166, 26, LateralMenuGamer166x26);
    update_index_pos();
    break;
  }

  case MODE_SELECTOR: {
    if (show_top) {
      draw_tops(gameIndex);
      break;
    }
    const int pong_row_y[NUM_MODES] = {32, 41, 50};
    const int artwork_row_y[NUM_MODES] = {27, 36, 44};
    /* Pong, Snake, Space Invaders, Road Fighter y Breakout tienen sus
     * opciones en las filas 32, 41 y 50 */
    const int *row_y =
        (gameIndex == PONG || gameIndex == SNAKE ||
         gameIndex == SPACE_INVADERS || gameIndex == ROADF ||
         gameIndex == BREAKOUT)
            ? pong_row_y
            : artwork_row_y;
    static int8_t old_arrow_y = 32;

    if (bg_menu == 0) {
      if (games[gameIndex].draw_mode_bg) {
        games[gameIndex].draw_mode_bg();
      } else {
        cleanLayer(LAYER_BG);
        draw_background(menu_asset_for(gameIndex));
      }
      /* Se tapan las opciones que el juego no tiene. */
      /* En el diseno de Pong las filas empiezan un pixel antes. */
      int tapa = row_y[MODOS_VISIBLES] - (row_y == pong_row_y ? 1 : 0);
      fill_rect(LAYER_BG, 0, tapa, 64, 64 - tapa, COLOR_BLACK);
      text_draw_centered(LAYER_BG, 57, "SELECT: TOP", COLOR_WHITE, 1);
      old_arrow_y = row_y[modeIndex];
      bg_menu = 1;
    }

    move_sprite(5, old_arrow_y, 5, row_y[modeIndex], 3, 5, selectArrow);
    old_arrow_y = row_y[modeIndex];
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
    if (gameIndex >= 0 && gameIndex < GAMES_COUNT &&
        games[gameIndex].draw_over) {
      games[gameIndex].draw_over();
    }
    break;

  default:
    break;
  }
  dirty = 0;
}

int main(void) {
  // Inicia el mouse PS/2 antes de habilitar interrupciones globales.
  ps2_mouse_init();

  asm volatile("csrw mtvec, %0" ::"r"(isr));
  asm volatile("csrsi mstatus, 8");

  max7219_init();
  kubix_led_init();
  sound_init();
  tops_load();

  clearLayers();
  render();

  for (;;) {
    int key = key_pop();
    if (key)
      handle_key(key);
    handle_time();
    poll_p2();
    render();
    sound_service();
    pantallas_tick();
    kubix_led_service();
  }
}
