#include "pong.h"
#include "../include/M5STACK.h"
#include "../include/max7219.h"

#define PONG_WIDTH 64
#define PONG_HEIGHT 64
#define PADDLE_WIDTH 2
#define LEFT_PADDLE_HEIGHT 10
#define RIGHT_PADDLE_HEIGHT 10
#define PADDLE_SPEED 1
#define BALL_SIZE 2
#define BALL_SPEED_START 2
#define BALL_SPEED_FIRST 3
#define BALL_SPEED_LAST 9
#define POINTS_TO_WIN 12
#define BUTTON_UP_MASK (1u << 4)
#define BUTTON_DOWN_MASK (1u << 5)
/* Keep the serve pause short so the first rally visibly starts at once. */
#define SERVE_DELAY_FRAMES 0

#define LEFT_PADDLE_X 3
#define RIGHT_PADDLE_X 59
#define SCORE_LEFT_EDGE 27
#define SCORE_RIGHT_X 37
#define SCORE_Y 3
#define SCORE_DIGIT_HEIGHT 9

static int paddle_y;
static int right_y;
static int old_paddle_y;
static int old_right_y;
static int ball_x;
static int ball_y;
static int old_ball_x;
static int old_ball_y;
static int ball_dx;
static int ball_dy;
static int ball_speed;
static int ball_step_remainder;
static int rally_hits;
static int serve_delay;
static int left_score;
static int right_score;
static int game_over;
static int needs_full_render;
static GameMode pong_mode;
static int pending_player_move;
static uint8_t nes_buttons_state;
static uint8_t ps2_buttons_state;

static int clamp_paddle_y(int y) {
  if (y < 0)
    return 0;
  if (y > PONG_HEIGHT - LEFT_PADDLE_HEIGHT)
    return PONG_HEIGHT - LEFT_PADDLE_HEIGHT;
  return y;
}

static int clamp_right_y(int y) {
  if (y < 0)
    return 0;
  if (y > PONG_HEIGHT - RIGHT_PADDLE_HEIGHT)
    return PONG_HEIGHT - RIGHT_PADDLE_HEIGHT;
  return y;
}

static void serve_ball(int direction, int inherited_dy, int starting_speed) {
  ball_x = (PONG_WIDTH - BALL_SIZE) / 2;
  ball_y = (PONG_HEIGHT - BALL_SIZE) / 2;
  ball_dx = direction;
  /* Never serve with a zero vertical component: that made the initial ball
   * look frozen on some displays even though it was moving horizontally. */
  ball_dy = inherited_dy == 0 ? 1 : inherited_dy;
  ball_speed = starting_speed;
  ball_step_remainder = 0;
  rally_hits = 0;
  serve_delay = SERVE_DELAY_FRAMES;
}

static void reset_match(void) {
  left_score = 0;
  right_score = 0;
  game_over = 0;
  paddle_y = (PONG_HEIGHT - LEFT_PADDLE_HEIGHT) / 2;
  right_y = (PONG_HEIGHT - RIGHT_PADDLE_HEIGHT) / 2;
  serve_ball(1, 0, BALL_SPEED_START);
  old_paddle_y = paddle_y;
  old_right_y = right_y;
  old_ball_x = ball_x;
  old_ball_y = ball_y;
  needs_full_render = 1;
  pending_player_move = 0;
  pantallas_evento(PANT_APAGAR);
  kubix_led_pong_start(0, 0);
}

void pong_init(GameMode mode) {
  pong_mode = mode;
  nes_buttons_state = 0;
  ps2_buttons_state = 0;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  reset_match();
}

void pong_set_controller_state(uint8_t nes_buttons, uint8_t ps2_buttons) {
  nes_buttons_state = nes_buttons;
  ps2_buttons_state = ps2_buttons;
}

int pong_input(int key) {
  /* B always returns to the previous menu; it is never a game control. */
  if (key == BTN_B)
    return GAME_EXIT_MODE;

  /* The interrupt controller maps its two vertical buttons to RIGHT/LEFT.
   * Keep UP/DOWN too, so Pong also works with the normalized arrow input. */
  if (pong_mode == SINGLE && (key == BTN_UP || key == BTN_RIGHT)) {
    /* Queue movement; pong_update() consumes at most one step per game tick.
     * This keeps input and the ball/CPU on the same clock. */
    pending_player_move = -1;
    return GAME_DIRTY;
  }

  if (pong_mode == SINGLE && (key == BTN_DOWN || key == BTN_LEFT)) {
    pending_player_move = 1;
    return GAME_DIRTY;
  }

  if (key == BTN_A)
    return GAME_REQ_PAUSE;

  return GAME_OK;
}

static void move_cpu(void) {
  int paddle_center = right_y + RIGHT_PADDLE_HEIGHT / 2;
  int ball_center = ball_y + BALL_SIZE / 2;

  if (paddle_center < ball_center)
    right_y = clamp_right_y(right_y + 1);
  else if (paddle_center > ball_center)
    right_y = clamp_right_y(right_y - 1);
}

static int overlaps_vertical(int y1, int h1, int y2, int h2) {
  return y1 < y2 + h2 && y1 + h1 > y2;
}

static int bounce_angle(int paddle_y, int paddle_height) {
  static const int angle_by_zone[8] = {-2, -1, -1, 0, 1, 1, 2, 2};
  int relative_y = (ball_y + BALL_SIZE / 2) - paddle_y;
  int zone = (relative_y * 8) / paddle_height;

  if (zone < 0)
    zone = 0;
  if (zone > 7)
    zone = 7;
  return angle_by_zone[zone];
}

static void accelerate_rally(void) {
  rally_hits++;
  if (rally_hits % 3 == 0 && ball_speed < BALL_SPEED_LAST) {
    if (ball_speed == BALL_SPEED_START)
      ball_speed = BALL_SPEED_FIRST;
    else
      ball_speed += BALL_SPEED_FIRST;
  }
}

static void score_point(int direction) {
  int inherited_dy = ball_dy;

  if (direction < 0)
    left_score++;
  else
    right_score++;

  pantallas_evento(PANT_GOL);
  kubix_led_pong_goal((unsigned)left_score, (unsigned)right_score);

  /* Every point starts the next rally at the slowest speed. */
  ball_speed = BALL_SPEED_FIRST;
  rally_hits = 0;

  if (left_score >= POINTS_TO_WIN || right_score >= POINTS_TO_WIN) {
    game_over = 1;
    return;
  }

  serve_ball(direction, inherited_dy, BALL_SPEED_FIRST);
}

void pong_update(void) {
  if (game_over)
    return;

  if (serve_delay > 0) {
    serve_delay--;
    return;
  }

  old_paddle_y = paddle_y;
  old_right_y = right_y;

  if (pong_mode != SINGLE) {
    int left_delta = !!(nes_buttons_state & BUTTON_DOWN_MASK) -
                     !!(nes_buttons_state & BUTTON_UP_MASK);
    int right_delta = !!(ps2_buttons_state & BUTTON_DOWN_MASK) -
                      !!(ps2_buttons_state & BUTTON_UP_MASK);
    paddle_y = clamp_paddle_y(paddle_y + left_delta * PADDLE_SPEED);
    right_y = clamp_right_y(right_y + right_delta * PADDLE_SPEED);
  } else if (pending_player_move != 0) {
    paddle_y = clamp_paddle_y(paddle_y + pending_player_move * PADDLE_SPEED);
  }
  pending_player_move = 0;

  /* SINGLE uses the CPU; MULTI and LOCAL use separate input devices. */
  if (pong_mode == SINGLE)
    move_cpu();

  old_ball_x = ball_x;
  old_ball_y = ball_y;

  /* Speeds are quarter-pixels per tick: 0.50 initially, then 0.75,
   * 1.50 and 2.25. The remainder keeps the fractional motion smooth. */
  if (ball_dx > 0) {
    ball_step_remainder += ball_speed;
    ball_x += ball_step_remainder / 4;
    ball_step_remainder %= 4;
  } else {
    ball_step_remainder -= ball_speed;
    while (ball_step_remainder < 0) {
      ball_x--;
      ball_step_remainder += 4;
    }
  }
  ball_y += ball_dy;

  if (ball_y <= 0) {
    ball_y = 0;
    if (ball_dy < 0)
      ball_dy = -ball_dy;
  } else if (ball_y >= PONG_HEIGHT - BALL_SIZE) {
    ball_y = PONG_HEIGHT - BALL_SIZE;
    if (ball_dy > 0)
      ball_dy = -ball_dy;
  }

  if (ball_dx < 0 && ball_x <= LEFT_PADDLE_X + PADDLE_WIDTH &&
      ball_x + BALL_SIZE >= LEFT_PADDLE_X &&
      overlaps_vertical(ball_y, BALL_SIZE, paddle_y, LEFT_PADDLE_HEIGHT)) {
    ball_x = LEFT_PADDLE_X + PADDLE_WIDTH;
    ball_dx = 1;
    ball_dy = bounce_angle(paddle_y, LEFT_PADDLE_HEIGHT);
    accelerate_rally();
  }

  if (ball_dx > 0 && ball_x + BALL_SIZE >= RIGHT_PADDLE_X &&
      ball_x <= RIGHT_PADDLE_X + PADDLE_WIDTH &&
      overlaps_vertical(ball_y, BALL_SIZE, right_y, RIGHT_PADDLE_HEIGHT)) {
    ball_x = RIGHT_PADDLE_X - BALL_SIZE;
    ball_dx = -1;
    ball_dy = bounce_angle(right_y, RIGHT_PADDLE_HEIGHT);
    accelerate_rally();
  }

  if (ball_x < -BALL_SIZE)
    score_point(1);
  else if (ball_x >= PONG_WIDTH)
    score_point(-1);
}

int pong_tick(void) {
  /* main.c already schedules this callback every GAME_TICK_MS. */
  pong_update();

  if (game_over) {
    kubix_led_win();
    pantallas_evento(PANT_COPA);
    return GAME_REQ_OVER;
  }
  kubix_led_pong_score((unsigned)left_score, (unsigned)right_score);
  return GAME_DIRTY;
}

void pong_mode_menu(void) {
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(pongMenu);
}

static void draw_court(void) {
  fill_rect(LAYER_BG, 0, 0, PONG_WIDTH, PONG_HEIGHT, 0x001);
  for (int y = 0; y < PONG_HEIGHT; y += 4)
    fill_rect(LAYER_BG, PONG_WIDTH / 2, y, 1, 2, COLOR_WHITE);
}

void pong_pause(void) {
  /* The pause screen clears both layers; redraw the complete court on resume. */
  needs_full_render = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(pongPause);
}

static const uint16_t * const score_digits[10] = {
    Num0, Num1, Num2, Num3, Num4,
    Num5, Num6, Num7, Num8, Num9,
};

static const int score_widths[10] = {6, 1, 6, 6, 6, 6, 6, 6, 6, 6};

static int score_number_width(int score) {
  int units = score % 10;

  if (score >= 10)
    return score_widths[score / 10] + 1 + score_widths[units];
  return score_widths[units];
}

static void draw_score_number(int score, int x) {
  int tens = score / 10;
  int units = score % 10;

  if (score >= 10) {
    draw_asset(LAYER_SPRITE, x, SCORE_Y, score_widths[tens],
               SCORE_DIGIT_HEIGHT, score_digits[tens]);
    x += score_widths[tens] + 1;
  }

  draw_asset(LAYER_SPRITE, x, SCORE_Y, score_widths[units],
             SCORE_DIGIT_HEIGHT, score_digits[units]);
}

static void draw_score(void) {
  int left_x = SCORE_LEFT_EDGE - score_number_width(left_score);

  fill_rect(LAYER_SPRITE, 15, SCORE_Y, 34, SCORE_DIGIT_HEIGHT,
            TRANSPARENT);
  draw_score_number(left_score, left_x);
  draw_score_number(right_score, SCORE_RIGHT_X);
}

void pong_game_over(void) {
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_court();
  draw_asset(LAYER_SPRITE, LEFT_PADDLE_X, paddle_y,
             PADDLE_WIDTH, LEFT_PADDLE_HEIGHT, PongPlayer1);
  draw_asset(LAYER_SPRITE, RIGHT_PADDLE_X, right_y,
             PADDLE_WIDTH, RIGHT_PADDLE_HEIGHT, PongPlayer2);
  draw_score();

  /* Put the crown directly above the winning score, not above the paddle. */
  if (left_score > right_score) {
    int score_x = SCORE_LEFT_EDGE - score_number_width(left_score);
    int crown_x = score_x + (score_number_width(left_score) - 6) / 2;
    draw_asset(LAYER_SPRITE, crown_x, 0, 6, 2, CrownPong);
  } else {
    int score_width = score_number_width(right_score);
    int crown_x = SCORE_RIGHT_X + (score_width - 6) / 2;
    draw_asset(LAYER_SPRITE, crown_x, 0, 6, 2, CrownPong);
  }

  /* Center the 36x25 restart prompt in the complete 64x64 display. */
  draw_asset(LAYER_SPRITE, (PONG_WIDTH - 36) / 2, (PONG_HEIGHT - 25) / 2,
             36, 25, PressAtoRestart);
}

void pong_render(void) {
  if (needs_full_render) {
    cleanLayer(LAYER_BG);
    cleanLayer(LAYER_SPRITE);
    draw_court();
    draw_asset(LAYER_SPRITE, LEFT_PADDLE_X, paddle_y,
               PADDLE_WIDTH, LEFT_PADDLE_HEIGHT, PongPlayer1);
    draw_asset(LAYER_SPRITE, RIGHT_PADDLE_X, right_y,
               PADDLE_WIDTH, RIGHT_PADDLE_HEIGHT, PongPlayer2);
    draw_asset(LAYER_SPRITE, ball_x, ball_y,
               BALL_SIZE, BALL_SIZE, PongBall);
    needs_full_render = 0;
  } else {
    if (old_paddle_y != paddle_y) {
      move_sprite(LEFT_PADDLE_X, old_paddle_y, LEFT_PADDLE_X, paddle_y,
                  PADDLE_WIDTH, LEFT_PADDLE_HEIGHT, PongPlayer1);
      old_paddle_y = paddle_y;
    }

    if (old_right_y != right_y) {
      move_sprite(RIGHT_PADDLE_X, old_right_y, RIGHT_PADDLE_X, right_y,
                  PADDLE_WIDTH, RIGHT_PADDLE_HEIGHT, PongPlayer2);
      old_right_y = right_y;
    }

    if (old_ball_x != ball_x || old_ball_y != ball_y) {
      move_sprite(old_ball_x, old_ball_y, ball_x, ball_y,
                  BALL_SIZE, BALL_SIZE, PongBall);
      old_ball_x = ball_x;
      old_ball_y = ball_y;
    }
  }

  draw_score();
}
