#ifndef KUBIX_EXTRAS_H
#define KUBIX_EXTRAS_H
/*
 * Une los juegos con los perifericos de include/:
 *   - puntajes por juego (top 3), guardados en la EEPROM si esta conectada
 *   - efectos en la pantalla M5Stack y en la matriz MAX7219
 *   - sonidos por I2S
 * Se incluye desde main.c despues de los juegos.
 */
#include <stdint.h>
#include "M5STACK.h"
#include "i2_eeprom.h"
#include "max7219.h"
#include "text.h"

/* ------------------------------ puntajes ---------------------------------- */
#define TOP_N 3
#define TOP_MAGIC 0x4B585031u /* "KXP1" */
#define TOP_ADDR 0x0100u

static struct {
  uint32_t magic;
  uint32_t v[GAMES_COUNT][TOP_N]; /* 0 = vacio */
} tops;
static uint8_t eeprom_ok;

static void tops_load(void) {
  eeprom_ok = i2c_init(27000000u) == HW_I2C_OK && eeprom_probe() == HW_I2C_OK &&
              eeprom_read_block(TOP_ADDR, (uint8_t *)&tops, sizeof tops) ==
                  HW_I2C_OK;
  if (!eeprom_ok || tops.magic != TOP_MAGIC) {
    for (int g = 0; g < GAMES_COUNT; g++)
      for (int i = 0; i < TOP_N; i++)
        tops.v[g][i] = 0;
    tops.magic = TOP_MAGIC;
  }
}

/* En Road Fighter el puntaje es el tiempo: gana el menor. */
static int tops_better(int game, uint32_t a, uint32_t b) {
  if (b == 0)
    return 1;
  return game == ROADF ? a < b : a > b;
}

static void tops_add(int game, uint32_t score) {
  if (score == 0)
    return;
  int pos = 0;
  while (pos < TOP_N && !tops_better(game, score, tops.v[game][pos]))
    pos++;
  if (pos == TOP_N)
    return;
  for (int i = TOP_N - 1; i > pos; i--)
    tops.v[game][i] = tops.v[game][i - 1];
  tops.v[game][pos] = score;
  if (pos == 0)
    kubix_led_record();
  if (eeprom_ok)
    eeprom_write_block(TOP_ADDR, (const uint8_t *)&tops, sizeof tops);
}

static void top_number(int y, int place, uint32_t value, int game) {
  char text[8];
  text[0] = (char)('1' + place);
  text[1] = 0;
  text_draw(LAYER_SPRITE, 10, y, text, COLOR_WHITE, 1);
  if (game == ROADF) /* minutos y segundos: MMSS */
    value = value / 60 * 100 + value % 60;
  text[6] = 0;
  for (int i = 5; i >= 0; i--) {
    text[i] = (char)('0' + value % 10);
    value /= 10;
  }
  text_draw(LAYER_SPRITE, 63 - 8 - font3x5_width(text), y, text, COLOR_CYAN, 1);
}

static void draw_tops(int game) {
  static const char *const names[GAMES_COUNT] = {
      "ROAD", "TETRIS", "BREAKOUT", "SNAKE", "INVADERS", "PONG"};
  clearLayers();
  fill_rect(LAYER_BG, 0, 0, 64, 64, COLOR_BLACK);
  text_draw_centered(LAYER_SPRITE, 3, names[game], COLOR_YELLOW, 1);
  text_draw_centered(LAYER_SPRITE, 12, "TOP SCORES", COLOR_WHITE, 1);
  for (int i = 0; i < TOP_N; i++)
    top_number(24 + 9 * i, i, tops.v[game][i], game);
  text_draw_centered(LAYER_SPRITE, 56, "B BACK", COLOR_WHITE, 1);
}

/* ------------------------ eventos de cada partida ------------------------- */
static struct {
  int score, lives, level, crash, left, right, dx, dy;
} ev;

static void extras_start(int game) {
  ev.score = ev.crash = ev.left = ev.right = ev.dx = ev.dy = 0;
  ev.lives = ev.level = 0;
  pantallas_evento(PANT_APAGAR);
  switch (game) {
  case ROADF:
    kubix_led_road_start(0, 0, 100);
    break;
  case TETRIS:
    kubix_led_tetris_start(0);
    break;
  case BREAKOUT:
    ev.lives = bk.lives;
    ev.level = bk.level;
    kubix_led_breakout_start(bk.lives, bk.level);
    break;
  case SNAKE:
    kubix_led_snake_start(3, 0);
    break;
  case SPACE_INVADERS:
    ev.lives = si_lives;
    ev.level = si_wave;
    kubix_led_space_start(si_lives, si_wave);
    break;
  case PONG:
    kubix_led_pong_start(0, 0);
    break;
  }
}

/* Puntaje con el que la partida entra a la tabla. */
static uint32_t extras_score(int game) {
  switch (game) {
  case TETRIS:
    return tetris.puntaje;
  case BREAKOUT:
    return (uint32_t)bk.score;
  case SNAKE:
    return (uint32_t)snake_score;
  case SPACE_INVADERS:
    return (uint32_t)si_score;
  case PONG:
    return (uint32_t)left_score;
  case ROADF:
    return rf.finished ? (rf.elapsed_ms + 500u) / 1000u : 0;
  default:
    return 0;
  }
}

/* Se llama despues de cada paso del juego: deduce los eventos de su estado. */
static void extras_tick(int game) {
  switch (game) {
  case ROADF:
    if (rf.crash_timer > ev.crash) {
      pantallas_evento(PANT_LLAMAS);
      kubix_led_road_crash();
      sound_play(SFX_CRASH);
    }
    ev.crash = rf.crash_timer;
    kubix_led_road_update(rf.elapsed_ms / 1000, (rf.velocity + 500) / 1000,
                          100);
    break;
  case TETRIS: {
    uint8_t e = tetris.eventos;
    if (tetris_mode != SINGLE)
      e |= tetris_p2.eventos;
    if ((int)tetris.puntaje != ev.score) {
      ev.score = (int)tetris.puntaje;
      kubix_led_tetris_score(tetris.puntaje);
    }
    if (e & TETRIS_EVT_NIVEL)
      pantallas_evento(PANT_CARITA);
    else if (e & (TETRIS_EVT_TETRIS | TETRIS_EVT_LINEA))
      pantallas_evento(PANT_EXPLOSION);
    if (e & (TETRIS_EVT_TETRIS | TETRIS_EVT_NIVEL)) {
      kubix_led_tetris_level(tetris.puntaje);
      sound_play(SFX_LEVEL);
    } else if (e & TETRIS_EVT_LINEA) {
      kubix_led_tetris_lines(tetris.puntaje);
      sound_play(SFX_LINE);
    } else if (e & TETRIS_EVT_FIJAR)
      sound_play(SFX_WALL);
    else if (e & TETRIS_EVT_ROTAR)
      sound_play(SFX_HIT);
    else if (e & TETRIS_EVT_MOVER)
      sound_play(SFX_MOVE);
    break;
  }
  case BREAKOUT:
    if (bk.lives < ev.lives) {
      pantallas_evento(PANT_LLAMAS);
      kubix_led_breakout_life_lost(bk.lives, bk.level);
    } else if (bk.level != ev.level) {
      pantallas_evento(PANT_CARITA);
      kubix_led_breakout_level(bk.lives, bk.level);
    }
    ev.lives = bk.lives;
    ev.level = bk.level;
    break;
  case SNAKE:
    if (snake_score > ev.score) {
      sound_play(SFX_POINT);
      pantallas_evento(PANT_CARITA);
      kubix_led_snake_apple(3 + snake_score, snake_score);
    }
    ev.score = snake_score;
    break;
  case SPACE_INVADERS:
    if (si_lives < ev.lives) {
      sound_play(SFX_LOST);
      kubix_led_space_life_lost(si_lives, si_wave);
    } else if (si_wave != ev.level) {
      kubix_led_space_wave(si_lives, si_wave);
    } else if (si_score > ev.score) {
      sound_play(SFX_HIT);
      pantallas_evento(PANT_EXPLOSION);
      kubix_led_space_enemy(si_lives, si_wave);
    }
    ev.score = si_score;
    ev.lives = si_lives;
    ev.level = si_wave;
    break;
  case PONG:
    if (left_score > ev.left || right_score > ev.right) {
      sound_play(SFX_POINT);
      pantallas_evento(PANT_GOL);
      kubix_led_pong_goal(left_score, right_score);
    } else if (ev.dx != 0 && (ball_dx > 0) != (ev.dx > 0))
      sound_play(SFX_HIT);
    else if (ev.dy != 0 && (ball_dy > 0) != (ev.dy > 0))
      sound_play(SFX_WALL);
    ev.left = left_score;
    ev.right = right_score;
    ev.dx = ball_dx;
    ev.dy = ball_dy;
    break;
  }
}

static void extras_over(int game) {
  int won = game == PONG || (game == ROADF && rf.finished);
  pantallas_evento(game == SNAKE ? PANT_CARA_MUERTA
                   : won         ? PANT_COPA
                                 : PANT_CALAVERA);
  if (game == ROADF && rf.finished)
    kubix_led_road_finish();
  else if (won)
    kubix_led_win();
  else
    kubix_led_game_over();
  if (game != ROADF) /* Road Fighter ya toca la meta */
    sound_play(SFX_OVER);
  tops_add(game, extras_score(game));
}

#endif
