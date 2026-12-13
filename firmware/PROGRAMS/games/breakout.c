/* Breakout para el panel HUB75. Las reglas, las medidas y los dibujos vienen
 * de software_juegos/breakout (version de PC). Un jugador; los modos MULTI y
 * LOCAL todavia se juegan como 1 PLAYER, igual que en Snake. */
#include "breakout.h"

enum {
  BK_SUB = 256, /* subpixeles por pixel */
  BK_CEILING = 6,
  BK_ROWS = 6,
  BK_COLS = 6,
  BK_BLOCKS = BK_ROWS * BK_COLS,
  BK_BLOCK_W = 7,
  BK_BLOCK_H = 2,
  BK_BLOCK_X = 6,
  BK_BLOCK_Y = 7,
  BK_PITCH_X = 9,
  BK_PITCH_Y = 3,
  BK_PADDLE_W = 12,
  BK_PADDLE_H = 2,
  BK_PADDLE_Y = 60,
  BK_PADDLE_SPEED = 512,
  BK_BALL = 2,
  BK_LIVES = 3,
  BK_SPEED_START = 160, /* subpixeles por paso de 20 ms */
  BK_SPEED_HIT = 5,
  BK_SPEED_LEVEL = 20,
  BK_SPEED_MAX = 448, /* menos de un bloque por paso: no se lo salta */
  BK_LOST_TICKS = 50,
  BK_INTRO_TICKS = 70,
  BK_MAX_SCORE = 9999
};

enum { BK_SERVE, BK_PLAYING, BK_LOST_BALL, BK_LEVEL_INTRO };

static struct {
  int32_t x, y; /* pelota, en subpixeles */
  int sx, sy, angle;
  int32_t paddle;
  int score, lives, level, speed, blocks_left;
  int phase, timer, launch;
  uint8_t alive[BK_ROWS][BK_COLS];
  uint32_t rng;
} bk;

static int bk_best;
static int bk_full;      /* redibujar todo */
static int bk_hud_dirty; /* cambiaron puntaje o vidas */
static int bk_old_ball_x, bk_old_ball_y, bk_old_paddle;
static int bk_old_phase;
static uint8_t bk_broken[BK_ROWS][BK_COLS]; /* bloques por borrar */

static const uint16_t *const bk_block_sprites[BK_ROWS] = {
    bk_RedBlock,   bk_OrangeBlock, bk_YellowBlock,
    bk_GreenBlock, bk_BlueBlock,   bk_PurpleBlock};
static const uint8_t bk_points[BK_ROWS] = {60, 50, 40, 30, 20, 10};
/* Direccion por cada 256 de velocidad: 15, 30, 45 y 60 grados. */
static const int16_t bk_dir[4][2] = {
    {66, 247}, {128, 222}, {181, 181}, {222, 128}};
static const uint16_t *const bk_digits[10] = {
    bk_Num0, bk_Num1, bk_Num2, bk_Num3, bk_Num4,
    bk_Num5, bk_Num6, bk_Num7, bk_Num8, bk_Num9};

static void bk_ball_on_paddle(void) {
  bk.x = bk.paddle + (BK_PADDLE_W - BK_BALL) / 2 * BK_SUB;
  bk.y = (BK_PADDLE_Y - BK_BALL) * BK_SUB;
}

static void bk_reset_wall(void) {
  for (int r = 0; r < BK_ROWS; r++)
    for (int c = 0; c < BK_COLS; c++) {
      bk.alive[r][c] = 1;
      bk_broken[r][c] = 0;
    }
  bk.blocks_left = BK_BLOCKS;
  bk.speed = BK_SPEED_START + (bk.level - 1) * BK_SPEED_LEVEL;
  if (bk.speed > BK_SPEED_MAX)
    bk.speed = BK_SPEED_MAX;
}

void breakout_init(GameMode mode) {
  (void)mode;
  bk.score = 0;
  bk.lives = BK_LIVES;
  bk.level = 1;
  bk.rng = (uint32_t)milliseconds() | 1u;
  bk_reset_wall();
  bk.paddle = (64 - BK_PADDLE_W) / 2 * BK_SUB;
  bk_ball_on_paddle();
  bk.phase = BK_SERVE;
  bk.launch = 0;
  bk_full = 1;
}

int breakout_input(int key) {
  switch (key) {
  case BTN_A:
  case BTN_UP:
    bk.launch = 1;
    break;
  case BTN_START:
    return GAME_REQ_PAUSE;
  case BTN_B:
    return GAME_EXIT_MODE;
  }
  return GAME_OK;
}

static void bk_hit_block(int r, int c) {
  bk.alive[r][c] = 0;
  bk_broken[r][c] = 1;
  bk.blocks_left--;
  bk.score += bk_points[r];
  if (bk.score > BK_MAX_SCORE)
    bk.score = BK_MAX_SCORE;
  bk.speed += BK_SPEED_HIT;
  if (bk.speed > BK_SPEED_MAX)
    bk.speed = BK_SPEED_MAX;
  bk_hud_dirty = 1;
  sound_play(SFX_HIT);
}

/* Cada bloque ocupa su casilla completa (9x3) para que la pelota no se cuele
 * entre dos vecinos; a los costados queda un pasillo. */
static int bk_find_block(int x, int y, int *row, int *col) {
  for (int r = 0; r < BK_ROWS; r++)
    for (int c = 0; c < BK_COLS; c++) {
      if (!bk.alive[r][c])
        continue;
      int bx = BK_BLOCK_X - 1 + c * BK_PITCH_X;
      int by = BK_BLOCK_Y + r * BK_PITCH_Y;
      if (x < bx + BK_PITCH_X && x + BK_BALL > bx && y < by + BK_PITCH_Y &&
          y + BK_BALL > by) {
        *row = r;
        *col = c;
        return 1;
      }
    }
  return 0;
}

static void bk_move_paddle(uint8_t pad) {
  int left = (pad & (1u << 6)) != 0;
  int right = (pad & (1u << 7)) != 0;
  if (left && !right)
    bk.paddle -= BK_PADDLE_SPEED;
  if (right && !left)
    bk.paddle += BK_PADDLE_SPEED;
  if (bk.paddle < 0)
    bk.paddle = 0;
  if (bk.paddle > (64 - BK_PADDLE_W) * BK_SUB)
    bk.paddle = (64 - BK_PADDLE_W) * BK_SUB;
}

/* El angulo depende de donde pega en la paleta. */
static void bk_bounce_paddle(void) {
  int off = bk.x / BK_SUB + BK_BALL / 2 - (bk.paddle / BK_SUB + BK_PADDLE_W / 2);
  int mag = off < 0 ? -off : off;
  bk.angle = mag <= 1 ? 0 : mag <= 3 ? 1 : mag <= 5 ? 2 : 3;
  if (off != 0)
    bk.sx = off > 0 ? 1 : -1;
  bk.sy = -1;
  bk.y = (BK_PADDLE_Y - BK_BALL) * BK_SUB;
  sound_play(SFX_POINT);
}

/* Mueve primero en x y luego en y, para saber de que lado pego.
 * Devuelve 1 si la pelota se perdio por abajo. */
static int bk_move_ball(void) {
  int vx = bk.sx * bk_dir[bk.angle][0] * bk.speed / 256;
  int vy = bk.sy * bk_dir[bk.angle][1] * bk.speed / 256;
  const int32_t max_x = (64 - BK_BALL) * BK_SUB;
  int r, c;

  int32_t before = bk.x;
  bk.x += vx;
  if (bk.x < 0) {
    bk.x = -bk.x;
    bk.sx = 1;
    sound_play(SFX_WALL);
  } else if (bk.x > max_x) {
    bk.x = 2 * max_x - bk.x;
    bk.sx = -1;
    sound_play(SFX_WALL);
  }
  if (bk_find_block(bk.x / BK_SUB, bk.y / BK_SUB, &r, &c)) {
    bk_hit_block(r, c);
    bk.x = before;
    bk.sx = -bk.sx;
  }

  before = bk.y;
  int old_bottom = bk.y / BK_SUB + BK_BALL;
  bk.y += vy;
  if (bk.y < BK_CEILING * BK_SUB) {
    bk.y = 2 * BK_CEILING * BK_SUB - bk.y;
    bk.sy = 1;
    sound_play(SFX_WALL);
  }
  if (bk_find_block(bk.x / BK_SUB, bk.y / BK_SUB, &r, &c)) {
    bk_hit_block(r, c);
    bk.y = before;
    bk.sy = -bk.sy;
  } else if (bk.sy > 0) {
    int x = bk.x / BK_SUB, px = bk.paddle / BK_SUB;
    int bottom = bk.y / BK_SUB + BK_BALL;
    if (old_bottom <= BK_PADDLE_Y && bottom > BK_PADDLE_Y &&
        x < px + BK_PADDLE_W && x + BK_BALL > px)
      bk_bounce_paddle();
  }
  return bk.y / BK_SUB >= 64;
}

int breakout_tick(void) {
  uint8_t pad = pad_held();
  int launch = bk.launch;
  bk.launch = 0;

  switch (bk.phase) {
  case BK_LEVEL_INTRO:
    if (--bk.timer <= 0)
      bk.phase = BK_SERVE;
    break;

  case BK_LOST_BALL:
    if (--bk.timer > 0)
      break;
    if (bk.lives == 0) {
      if (bk.score > bk_best)
        bk_best = bk.score;
      return GAME_REQ_OVER;
    }
    bk.paddle = (64 - BK_PADDLE_W) / 2 * BK_SUB;
    bk_ball_on_paddle();
    bk.phase = BK_SERVE;
    break;

  case BK_SERVE:
    bk_move_paddle(pad);
    bk_ball_on_paddle();
    if (launch) {
      bk.rng ^= bk.rng << 13;
      bk.rng ^= bk.rng >> 17;
      bk.rng ^= bk.rng << 5;
      bk.angle = 2;
      bk.sx = (bk.rng & 1u) ? 1 : -1;
      bk.sy = -1;
      bk.phase = BK_PLAYING;
      sound_play(SFX_SHOOT);
    }
    break;

  case BK_PLAYING:
    bk_move_paddle(pad);
    if (bk_move_ball()) {
      bk.lives--;
      bk_hud_dirty = 1;
      bk.phase = BK_LOST_BALL;
      bk.timer = BK_LOST_TICKS;
      sound_play(SFX_LOST);
    } else if (bk.blocks_left == 0) {
      bk.level++;
      bk_reset_wall();
      bk_ball_on_paddle();
      bk.phase = BK_LEVEL_INTRO;
      bk.timer = BK_INTRO_TICKS;
      bk_full = 1;
      sound_play(SFX_LEVEL);
    }
    break;
  }
  return GAME_DIRTY;
}

/* ------------------------------------------------------------------ dibujo */

static void bk_draw_hud(void) {
  fill_rect(LAYER_SPRITE, 0, 0, 64, 6, TRANSPARENT);
  int value = bk.score;
  for (int i = 3; i >= 0; i--) {
    draw_asset(LAYER_SPRITE, 1 + i * 4, 1, 3, 5, bk_digits[value % 10]);
    value /= 10;
  }
  for (int i = 0; i < bk.lives; i++)
    draw_asset(LAYER_SPRITE, 58 - i * 6, 2, 5, 3, bk_LifeIcon);
}

static void bk_draw_ball(int x, int y) {
  if (y <= 64 - BK_BALL)
    draw_asset(LAYER_SPRITE, x, y, BK_BALL, BK_BALL, bk_Ball);
}

void breakout_render(void) {
  int ball_x = bk.x / BK_SUB, ball_y = bk.y / BK_SUB;
  int paddle = bk.paddle / BK_SUB;

  if (bk_full) {
    draw_background(bk_Escenario);
    cleanLayer(LAYER_SPRITE);
    for (int r = 0; r < BK_ROWS; r++)
      for (int c = 0; c < BK_COLS; c++)
        if (bk.alive[r][c])
          draw_asset(LAYER_SPRITE, BK_BLOCK_X + c * BK_PITCH_X,
                     BK_BLOCK_Y + r * BK_PITCH_Y, BK_BLOCK_W, BK_BLOCK_H,
                     bk_block_sprites[r]);
    bk_hud_dirty = 1;
    bk_old_phase = -1;
    bk_full = 0;
  } else {
    fill_rect(LAYER_SPRITE, bk_old_ball_x, bk_old_ball_y, BK_BALL, BK_BALL,
              TRANSPARENT);
    if (bk_old_paddle != paddle)
      fill_rect(LAYER_SPRITE, bk_old_paddle, BK_PADDLE_Y, BK_PADDLE_W,
                BK_PADDLE_H, TRANSPARENT);
  }

  for (int r = 0; r < BK_ROWS; r++)
    for (int c = 0; c < BK_COLS; c++)
      if (bk_broken[r][c]) {
        fill_rect(LAYER_SPRITE, BK_BLOCK_X + c * BK_PITCH_X,
                  BK_BLOCK_Y + r * BK_PITCH_Y, BK_BLOCK_W, BK_BLOCK_H,
                  TRANSPARENT);
        bk_broken[r][c] = 0;
      }

  if (bk_hud_dirty) {
    bk_draw_hud();
    bk_hud_dirty = 0;
  }

  if (bk.phase != bk_old_phase) {
    fill_rect(LAYER_SPRITE, 0, 34, 64, 16, TRANSPARENT);
    if (bk.phase == BK_SERVE)
      text_draw_centered(LAYER_SPRITE, 42, "PRESS A", COLOR_WHITE, 1);
    if (bk.phase == BK_LEVEL_INTRO) {
      char level[12] = "LEVEL ";
      font3x5_append_number(level, (uint16_t)bk.level);
      text_draw_centered(LAYER_SPRITE, 36, level, COLOR_YELLOW, 1);
    }
    bk_old_phase = bk.phase;
  }

  draw_asset(LAYER_SPRITE, paddle, BK_PADDLE_Y, BK_PADDLE_W, BK_PADDLE_H,
             bk_PlayerBT);
  if (bk.phase != BK_LOST_BALL)
    bk_draw_ball(ball_x, ball_y);

  bk_old_ball_x = ball_x;
  bk_old_ball_y = ball_y < 62 ? ball_y : 62;
  bk_old_paddle = paddle;
}

void breakout_mode_menu(void) {
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_asset(LAYER_BG, 0, 0, 64, 26, bk_MainMenuV2);
  text_draw(LAYER_BG, 12, 32, "1 PLAYER", COLOR_WHITE, 1);
  text_draw(LAYER_BG, 12, 41, "MULTI", COLOR_WHITE, 1);
  text_draw(LAYER_BG, 12, 50, "LOCAL", COLOR_WHITE, 1);
}

void breakout_pause(void) {
  bk_full = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  text_draw_centered(LAYER_SPRITE, 14, "PAUSE", COLOR_YELLOW, 2);
  text_draw_centered(LAYER_SPRITE, 36, "A RESUME", COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 45, "B QUIT", COLOR_WHITE, 1);
}

void breakout_over(void) {
  char score[12] = "SCORE ";
  char best[12] = "BEST ";
  font3x5_append_number(score, (uint16_t)bk.score);
  font3x5_append_number(best, (uint16_t)bk_best);
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  text_draw_centered(LAYER_SPRITE, 4, "GAME", COLOR_RED, 2);
  text_draw_centered(LAYER_SPRITE, 16, "OVER", COLOR_RED, 2);
  text_draw_centered(LAYER_SPRITE, 32, score, COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 40, best, COLOR_CYAN, 1);
  text_draw_centered(LAYER_SPRITE, 50, "A AGAIN", COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 57, "B MENU", COLOR_WHITE, 1);
}
