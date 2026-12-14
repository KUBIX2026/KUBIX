#ifndef KUBIX_LEDS_H
#define KUBIX_LEDS_H
/* Efectos en la matriz MAX7219 y en las pantallas M5Stack segun el estado de
 * cada juego. Se incluye desde main.c despues de los juegos. */
#include <stdint.h>
#include "M5STACK.h"
#include "max7219.h"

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
    }
    ev.crash = rf.crash_timer;
    kubix_led_road_update(rf.elapsed_ms / 1000, (rf.velocity + 500) / 1000,
                          100);
    break;
  case TETRIS: {
    uint8_t e = tetris.eventos;
    if (tetris_mode != SINGLE)
      e |= tetris_p2.eventos;
    uint32_t puntos = tetris_get_score();
    if ((int)puntos != ev.score) {
      ev.score = (int)puntos;
      kubix_led_tetris_score(puntos);
    }
    if (e & TETRIS_EVT_NIVEL)
      pantallas_evento(PANT_CARITA);
    else if (e & (TETRIS_EVT_TETRIS | TETRIS_EVT_LINEA))
      pantallas_evento(PANT_EXPLOSION);
    if (e & (TETRIS_EVT_TETRIS | TETRIS_EVT_NIVEL))
      kubix_led_tetris_level(tetris.puntaje);
    else if (e & TETRIS_EVT_LINEA)
      kubix_led_tetris_lines(tetris.puntaje);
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
      pantallas_evento(PANT_CARITA);
      kubix_led_snake_apple(3 + snake_score, snake_score);
    }
    ev.score = snake_score;
    break;
  case SPACE_INVADERS:
    if (si_lives < ev.lives) {
      kubix_led_space_life_lost(si_lives, si_wave);
    } else if (si_wave != ev.level) {
      kubix_led_space_wave(si_lives, si_wave);
    } else if (si_score > ev.score) {
      pantallas_evento(PANT_EXPLOSION);
      kubix_led_space_enemy(si_lives, si_wave);
    }
    ev.score = si_score;
    ev.lives = si_lives;
    ev.level = si_wave;
    break;
  case PONG:
    if (left_score > ev.left || right_score > ev.right) {
      pantallas_evento(PANT_GOL);
      kubix_led_pong_goal(left_score, right_score);
    }
    ev.left = left_score;
    ev.right = right_score;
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
}

#endif
