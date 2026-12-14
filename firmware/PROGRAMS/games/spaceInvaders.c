#include "spaceInvaders.h"
#include "../include/M5STACK.h"
#include "../include/max7219.h"

/* el fondo y las barreras van en LAYER_BG; lo que se mueve, en
 * LAYER_SPRITE. En cada paso se borra solo lo que cambio y se vuelve a pintar
 * lo que quedo debajo de lo borrado.
 */

#define SI_TICK_MS 20 /* GAME_TICK_MS de main.c */
#define SI_STEP_MS 16 /* un paso de la logica */

#define SI_HUD_H 7 /* franja de arriba con el puntaje y las vidas */
#define SI_ROWS 4
#define SI_COLS 6
#define SI_ALIEN_W 7
#define SI_ALIEN_H 5
#define SI_PITCH_X 9
#define SI_PITCH_Y 7
#define SI_FORMATION_X 6
#define SI_FORMATION_Y 14
#define SI_DROP 3
#define SI_MARCH_MIN 4
#define SI_SHIP_W 7
#define SI_SHIP_H 5
#define SI_SHIP_Y 55
#define SI_SHIP_START_X 28
#define SI_SHIP_MIN_X 1
#define SI_SHIP_MAX_X (64 - SI_SHIP_W - 1)
#define SI_START_LIVES 3
#define SI_LIFE_W 5
#define SI_LIFE_H 3
#define SI_SHOT_H 3
#define SI_SHOT_SPEED 2 /* px por paso */
#define SI_DYING_STEPS 70
#define SI_ALIEN_SHOTS 3
#define SI_ALIEN_SHOT_W 2
#define SI_ALIEN_SHOT_H 4
#define SI_GROUND_Y 62
#define SI_SHIELDS 4
#define SI_SHIELD_W 9
#define SI_SHIELD_H 6
#define SI_SHIELD_Y 46
#define SI_SHIELD_FIRST_X 4
#define SI_SHIELD_STEP 16
#define SI_SAUCER_W 9
#define SI_SAUCER_H 4
#define SI_SAUCER_Y 8
#define SI_SAUCER_MOVE_STEPS 2
#define SI_EXPLOSIONS 6
#define SI_ALIEN_EXPLOSION_STEPS 12
#define SI_POPUP_STEPS 50
#define SI_WAVE_INTRO_STEPS 90
#define SI_ENDING_STEPS 45 /* se ve el final antes de la pantalla GAME OVER */
#define SI_MAX_SCORE 9999
#define SI_SCORE_BAND_Y 27 /* franja libre de siGameOver para el puntaje */

enum { SI_PLAYING, SI_DYING, SI_WAVE_INTRO, SI_ENDING };

typedef struct {
  int x, y;
  int active;
} SiShot;

typedef struct {
  int x, y; /* esquina de la casilla [0][0], aunque esa columna ya no exista */
  int dir;
  int frame;
  uint8_t alive[SI_ROWS][SI_COLS];
  int alive_count;
  int march_timer;
} SiFormation;

typedef struct {
  int x;
  int dir;
  int active;
  int move_timer;
  int points;
  int spawn_timer;
} SiSaucer;

typedef struct {
  int x, y;
  int points; /* 0 = explosion de alien; si no, puntos ganados con el ovni */
  int timer;
} SiExplosion;

static int si_ship_x;
static int si_lives;
static int si_score;
static SiShot si_shot;
static int si_fire_request; /* A se presiono desde el ultimo paso */
static SiFormation si_aliens;
static SiShot si_alien_shots[SI_ALIEN_SHOTS];
static int si_alien_shot_timer;
static int si_alien_fire_timer;
/* Barreras: un bit por pixel, 1 = roto (asi ocupan 28 bytes de RAM). El
 * color de cada pixel sano sale de siBunker, que esta en la flash. */
#define SI_SHIELD_PIXELS (SI_SHIELD_W * SI_SHIELD_H)
static uint8_t si_shield_broken[SI_SHIELDS][(SI_SHIELD_PIXELS + 7) / 8];
static int si_shield_dirty[SI_SHIELDS]; /* hay que redibujarla */
static SiSaucer si_saucer;
static SiExplosion si_explosions[SI_EXPLOSIONS];
static int si_wave;
static int si_phase;
static int si_phase_timer;
static int si_steps; /* pasos de la partida; sirve para las animaciones */
static int si_elapsed_ms;
static uint8_t si_nes_buttons;
static uint8_t si_ps2_buttons;
static uint32_t si_rng = 0x9E3779B9;

/* Lo que si_render tiene que dibujar. */
static int si_needs_full_render;
static int si_changed;     /* hubo al menos un paso desde el ultimo render */
static int si_hud_changed; /* cambiaron el puntaje, las vidas o la oleada */

static const uint8_t si_row_kind[SI_ROWS] = {0, 1, 2, 2};
static const int si_kind_points[3] = {30, 20, 10};
static const int si_saucer_points[4] = {50, 100, 150, 300};
static const uint16_t *const si_alien_sprites[3][2] = {
    {siAlienA1, siAlienA2}, {siAlienB1, siAlienB2}, {siAlienC1, siAlienC2}};

/* ---------------------------------------------------------------- ayudas */

static int si_random_below(int n) { /* xorshift32 */
  si_rng ^= si_rng << 13;
  si_rng ^= si_rng >> 17;
  si_rng ^= si_rng << 5;
  return (int)(si_rng % (uint32_t)n);
}

static int si_overlaps(int ax, int ay, int aw, int ah, int bx, int by, int bw,
                       int bh) {
  return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static int si_shield_x(int s) { return SI_SHIELD_FIRST_X + s * SI_SHIELD_STEP; }

/* 1 si el pixel i de la barrera s esta sano. Los pixeles transparentes de
 * siBunker (la forma de la barrera) nunca lo estan. */
static int si_shield_solid(int s, int i) {
  return siBunker[i] != TRANSPARENT &&
         !(si_shield_broken[s][i >> 3] & (1 << (i & 7)));
}

static void si_shield_break(int s, int i) {
  si_shield_broken[s][i >> 3] |= (uint8_t)(1 << (i & 7));
  si_shield_dirty[s] = 1;
}

/* La formacion acelera a medida que pierde aliens y en cada oleada. */
static int si_march_interval(void) {
  int speedup = si_wave > 5 ? 4 : si_wave - 1;
  int steps = SI_MARCH_MIN + si_aliens.alive_count - speedup;
  return steps < SI_MARCH_MIN ? SI_MARCH_MIN : steps;
}

static int si_fire_delay(void) {
  int slowest = 70 - 8 * (si_wave > 6 ? 5 : si_wave - 1);
  return slowest / 3 + si_random_below(slowest);
}

static int si_saucer_delay(void) { return 900 + si_random_below(600); }

/* ---------------------------------------------------------------- partida */

static void si_add_explosion(int x, int y, int points) {
  for (int i = 0; i < SI_EXPLOSIONS; i++)
    if (si_explosions[i].timer == 0) {
      si_explosions[i].x = x;
      si_explosions[i].y = y;
      si_explosions[i].points = points;
      si_explosions[i].timer =
          points ? SI_POPUP_STEPS : SI_ALIEN_EXPLOSION_STEPS;
      return;
    }
}

static void si_add_score(int points) {
  si_score += points;
  pantallas_evento(PANT_EXPLOSION);
  kubix_led_space_enemy((unsigned)si_lives, (unsigned)si_wave);
  if (si_score > SI_MAX_SCORE)
    si_score = SI_MAX_SCORE;
  si_hud_changed = 1;
}

static void si_start_wave(void) {
  SiFormation *f = &si_aliens;
  int lower = si_wave > 4 ? 3 : si_wave - 1; /* cada oleada empieza mas abajo */
  f->x = SI_FORMATION_X;
  f->y = SI_FORMATION_Y + lower * 2;
  f->dir = 1;
  f->frame = 0;
  for (int r = 0; r < SI_ROWS; r++)
    for (int c = 0; c < SI_COLS; c++)
      f->alive[r][c] = 1;
  f->alive_count = SI_ROWS * SI_COLS;
  f->march_timer = si_march_interval();

  for (int s = 0; s < SI_SHIELDS; s++) {
    for (int i = 0; i < (SI_SHIELD_PIXELS + 7) / 8; i++)
      si_shield_broken[s][i] = 0;
    si_shield_dirty[s] = 1;
  }
  si_ship_x = SI_SHIP_START_X;
  kubix_led_space_wave((unsigned)si_lives, (unsigned)si_wave);
  for (int i = 0; i < SI_ALIEN_SHOTS; i++)
    si_alien_shots[i].active = 0;
  for (int i = 0; i < SI_EXPLOSIONS; i++)
    si_explosions[i].timer = 0;
  si_saucer.active = 0;
  si_saucer.spawn_timer = si_saucer_delay();
  si_alien_fire_timer = si_fire_delay();
}

/* Rompe la barrera alrededor del punto del impacto (coordenadas locales). */
static void si_damage_shield(int s, int lx, int ly) {
  static const int crater[5][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
  for (int i = 0; i < 7; i++) {
    int dx = i < 5 ? crater[i][0] : si_random_below(5) - 2;
    int dy = i < 5 ? crater[i][1] : si_random_below(3) - 1;
    int x = lx + dx, y = ly + dy;
    if (x >= 0 && x < SI_SHIELD_W && y >= 0 && y < SI_SHIELD_H)
      si_shield_break(s, y * SI_SHIELD_W + x);
  }
}

/* Devuelve 1 si el punto toca una parte sana de alguna barrera y la rompe. */
static int si_hit_shield(int x, int y) {
  if (y < SI_SHIELD_Y || y >= SI_SHIELD_Y + SI_SHIELD_H)
    return 0;
  for (int s = 0; s < SI_SHIELDS; s++) {
    int lx = x - si_shield_x(s), ly = y - SI_SHIELD_Y;
    if (lx < 0 || lx >= SI_SHIELD_W)
      continue;
    if (!si_shield_solid(s, ly * SI_SHIELD_W + lx))
      return 0;
    si_damage_shield(s, lx, ly);
    return 1;
  }
  return 0;
}

/* Los aliens que bajan hasta las barreras se las van comiendo. */
static void si_aliens_eat_shields(void) {
  const SiFormation *f = &si_aliens;
  for (int r = 0; r < SI_ROWS; r++)
    for (int c = 0; c < SI_COLS; c++) {
      if (!f->alive[r][c])
        continue;
      int ax = f->x + c * SI_PITCH_X, ay = f->y + r * SI_PITCH_Y;
      for (int s = 0; s < SI_SHIELDS; s++) {
        if (!si_overlaps(ax, ay, SI_ALIEN_W, SI_ALIEN_H, si_shield_x(s),
                         SI_SHIELD_Y, SI_SHIELD_W, SI_SHIELD_H))
          continue;
        for (int y = 0; y < SI_SHIELD_H; y++)
          for (int x = 0; x < SI_SHIELD_W; x++)
            if (si_overlaps(ax, ay, SI_ALIEN_W, SI_ALIEN_H, si_shield_x(s) + x,
                            SI_SHIELD_Y + y, 1, 1))
              si_shield_break(s, y * SI_SHIELD_W + x);
      }
    }
}

static int si_hit_alien(int x, int y) {
  SiFormation *f = &si_aliens;
  int dx = x - f->x, dy = y - f->y;
  if (dx < 0 || dy < 0)
    return 0;
  int c = dx / SI_PITCH_X, r = dy / SI_PITCH_Y;
  if (c >= SI_COLS || r >= SI_ROWS || dx % SI_PITCH_X >= SI_ALIEN_W ||
      dy % SI_PITCH_Y >= SI_ALIEN_H || !f->alive[r][c])
    return 0;
  f->alive[r][c] = 0;
  f->alive_count--;
  si_add_explosion(f->x + c * SI_PITCH_X, f->y + r * SI_PITCH_Y, 0);
  return si_kind_points[si_row_kind[r]];
}

static int si_hit_saucer(int x, int y) {
  SiSaucer *u = &si_saucer;
  if (!u->active ||
      !si_overlaps(x, y, 1, 1, u->x, SI_SAUCER_Y, SI_SAUCER_W, SI_SAUCER_H))
    return 0;
  u->active = 0;
  u->spawn_timer = si_saucer_delay();
  si_add_explosion(u->x, SI_SAUCER_Y, u->points);
  return u->points;
}

static void si_move_shot(void) {
  si_shot.y--;
  if (si_shot.y < SI_HUD_H) {
    si_shot.active = 0;
    return;
  }
  int points = si_hit_alien(si_shot.x, si_shot.y);
  if (!points)
    points = si_hit_saucer(si_shot.x, si_shot.y);
  if (points) {
    si_add_score(points);
    si_shot.active = 0;
    return;
  }
  if (si_hit_shield(si_shot.x, si_shot.y)) {
    si_shot.active = 0;
    return;
  }
  for (int i = 0; i < SI_ALIEN_SHOTS; i++) {
    SiShot *a = &si_alien_shots[i];
    if (a->active && si_overlaps(si_shot.x, si_shot.y, 1, SI_SHOT_H, a->x,
                                 a->y, SI_ALIEN_SHOT_W, SI_ALIEN_SHOT_H)) {
      a->active = 0;
      si_shot.active = 0;
      return;
    }
  }
}

/* Botones presionados ahora, tal como los guarda el hardware del mando en su
 * registro (nes_top.v): bit 0 A, 4 arriba, 6 izquierda, 7 derecha. */
#define SI_HELD_A 0x01
#define SI_HELD_UP 0x10
#define SI_HELD_LEFT 0x40
#define SI_HELD_RIGHT 0x80

/* Lee el mando: izquierda/derecha mantenidas mueven 1 px por paso y A (o
 * arriba) mantenido dispara. Un solo disparo de la nave a la vez. */
static void si_update_ship(void) {
  /* El estado ya fue normalizado por main.c; no dependemos de un IO_BUTTONS
   * que no existe en todas las configuraciones del SoC. */
  uint32_t held = (uint32_t)(si_nes_buttons | si_ps2_buttons);
  int left = (held & SI_HELD_LEFT) != 0, right = (held & SI_HELD_RIGHT) != 0;
  if (left && !right && si_ship_x > SI_SHIP_MIN_X)
    si_ship_x--;
  if (right && !left && si_ship_x < SI_SHIP_MAX_X)
    si_ship_x++;
  if ((si_fire_request || (held & (SI_HELD_A | SI_HELD_UP))) &&
      !si_shot.active) {
    si_shot.x = si_ship_x + SI_SHIP_W / 2;
    si_shot.y = SI_SHIP_Y - SI_SHOT_H;
    si_shot.active = 1;
  }
  si_fire_request = 0;
  for (int i = 0; i < SI_SHOT_SPEED && si_shot.active; i++)
    si_move_shot();
}

/* Avanza la formacion un pixel; al tocar un borde baja y cambia de sentido. */
static void si_march(void) {
  SiFormation *f = &si_aliens;
  int first = SI_COLS, last = -1;
  for (int c = 0; c < SI_COLS; c++)
    for (int r = 0; r < SI_ROWS; r++)
      if (f->alive[r][c]) {
        if (c < first)
          first = c;
        if (c > last)
          last = c;
      }
  int left = f->x + first * SI_PITCH_X;
  int right = f->x + last * SI_PITCH_X + SI_ALIEN_W;
  if ((f->dir > 0 && right >= 63) || (f->dir < 0 && left <= 1)) {
    f->y += SI_DROP;
    f->dir = -f->dir;
  } else {
    f->x += f->dir;
  }
  f->frame ^= 1;
  si_aliens_eat_shields();
}

static int si_aliens_landed(void) {
  const SiFormation *f = &si_aliens;
  for (int r = SI_ROWS - 1; r >= 0; r--)
    for (int c = 0; c < SI_COLS; c++)
      if (f->alive[r][c])
        return f->y + r * SI_PITCH_Y + SI_ALIEN_H > SI_SHIP_Y;
  return 0;
}

/* Dispara desde el alien mas bajo de una columna; a veces apunta a la nave. */
static void si_update_alien_fire(void) {
  if (--si_alien_fire_timer > 0)
    return;
  si_alien_fire_timer = si_fire_delay();
  int slot = -1;
  for (int i = 0; i < SI_ALIEN_SHOTS; i++)
    if (!si_alien_shots[i].active)
      slot = i;
  if (slot < 0)
    return;

  const SiFormation *f = &si_aliens;
  int columns[SI_COLS], count = 0, aimed = -1;
  for (int c = 0; c < SI_COLS; c++)
    for (int r = 0; r < SI_ROWS; r++)
      if (f->alive[r][c]) {
        columns[count++] = c;
        break;
      }
  if (count == 0)
    return;
  if (si_random_below(3) == 0) {
    int d = si_ship_x + SI_SHIP_W / 2 - f->x;
    int c = d < 0 ? -1 : d / SI_PITCH_X;
    for (int i = 0; i < count; i++)
      if (columns[i] == c)
        aimed = c;
  }
  int c = aimed >= 0 ? aimed : columns[si_random_below(count)];
  int r = SI_ROWS - 1;
  while (!f->alive[r][c])
    r--;
  si_alien_shots[slot].x = f->x + c * SI_PITCH_X + SI_ALIEN_W / 2 - 1;
  si_alien_shots[slot].y = f->y + r * SI_PITCH_Y + SI_ALIEN_H;
  si_alien_shots[slot].active = 1;
}

static void si_kill_ship(void) {
  si_lives--;
  kubix_led_space_life_lost((unsigned)si_lives, (unsigned)si_wave);
  pantallas_evento(si_lives ? PANT_EXPLOSION : PANT_CALAVERA);
  si_shot.active = 0;
  for (int i = 0; i < SI_ALIEN_SHOTS; i++)
    si_alien_shots[i].active = 0;
  si_phase = SI_DYING;
  si_phase_timer = SI_DYING_STEPS;
  si_hud_changed = 1;
}

static void si_update_alien_shots(void) {
  if (++si_alien_shot_timer < (si_wave == 1 ? 3 : 2))
    return;
  si_alien_shot_timer = 0;
  for (int i = 0; i < SI_ALIEN_SHOTS; i++) {
    SiShot *a = &si_alien_shots[i];
    if (!a->active)
      continue;
    a->y++;
    int bottom = a->y + SI_ALIEN_SHOT_H - 1;
    if (bottom >= SI_GROUND_Y || si_hit_shield(a->x, bottom) ||
        si_hit_shield(a->x + 1, bottom)) {
      a->active = 0;
      continue;
    }
    if (si_overlaps(a->x, a->y, SI_ALIEN_SHOT_W, SI_ALIEN_SHOT_H,
                    si_ship_x + 1, SI_SHIP_Y + 1, SI_SHIP_W - 2,
                    SI_SHIP_H - 1)) {
      si_kill_ship();
      return;
    }
  }
}

static void si_update_saucer(void) {
  SiSaucer *u = &si_saucer;
  if (!u->active) {
    if (--u->spawn_timer == 0) {
      u->active = 1;
      u->dir = si_random_below(2) ? 1 : -1;
      u->x = u->dir > 0 ? -SI_SAUCER_W : 64;
      u->points = si_saucer_points[si_random_below(4)];
      u->move_timer = 0;
    }
    return;
  }
  if (++u->move_timer < SI_SAUCER_MOVE_STEPS)
    return;
  u->move_timer = 0;
  u->x += u->dir;
  if (u->x < -SI_SAUCER_W || u->x > 64) {
    u->active = 0;
    u->spawn_timer = si_saucer_delay();
  }
}

/* Un paso de la logica. Devuelve 1 cuando la partida termina. */
static int si_step(void) {
  si_steps++;
  for (int i = 0; i < SI_EXPLOSIONS; i++)
    if (si_explosions[i].timer)
      si_explosions[i].timer--;

  if (si_phase == SI_WAVE_INTRO) {
    if (--si_phase_timer == 0)
      si_phase = SI_PLAYING;
    return 0;
  }
  if (si_phase == SI_DYING) {
    if (--si_phase_timer > 0)
      return 0;
    si_ship_x = SI_SHIP_START_X;
    si_phase = SI_PLAYING;
    return si_lives == 0;
  }

  si_update_ship();
  if (--si_aliens.march_timer == 0) {
    si_march();
    if (si_aliens_landed())
      return 1;
    si_aliens.march_timer = si_march_interval();
  }
  si_update_alien_fire();
  si_update_alien_shots();
  si_update_saucer();

  /* Si la nave acaba de caer, la oleada nueva espera a la explosion. */
  if (si_aliens.alive_count == 0 && si_phase == SI_PLAYING) {
    si_wave++;
    si_start_wave();
    si_phase = SI_WAVE_INTRO;
    si_phase_timer = SI_WAVE_INTRO_STEPS;
    si_hud_changed = 1;
  }
  return 0;
}

/* ---------------------------------------------------------------- dibujo */

/* Sprite en la capa de sprites sin escribir sus pixeles transparentes (asi no
 * borra lo que tiene debajo), recortado a la pantalla. */
static void si_draw_sprite(const uint16_t *sprite, int x, int y, int w, int h) {
  for (int row = 0; row < h; row++)
    for (int col = 0; col < w; col++) {
      uint16_t c = sprite[row * w + col];
      int px = x + col, py = y + row;
      if (c != TRANSPARENT && px >= 0 && px < 64 && py >= 0 && py < 64)
        hub75_draw_pixel(LAYER_SPRITE, (uint8_t)px, (uint8_t)py, c);
    }
}

/* Una barrera en la capa de fondo: donde esta rota se ve el escenario. */
static void si_draw_shield(int s) {
  for (int y = 0; y < SI_SHIELD_H; y++)
    for (int x = 0; x < SI_SHIELD_W; x++) {
      int px = si_shield_x(s) + x, py = SI_SHIELD_Y + y, i = y * SI_SHIELD_W + x;
      uint16_t c = si_shield_solid(s, i) ? siBunker[i] : siField[py * 64 + px];
      hub75_draw_pixel(LAYER_BG, (uint8_t)px, (uint8_t)py, c);
    }
}

/* Puntaje (4 cifras) a la izquierda y una nave chica por vida a la derecha. */
static void si_draw_hud(void) {
  char score[6] = "";
  if (si_score < 1000)
    score[0] = '0', score[1] = 0;
  if (si_score < 100)
    score[1] = '0', score[2] = 0;
  if (si_score < 10)
    score[2] = '0', score[3] = 0;
  font3x5_append_number(score, (uint16_t)si_score);
  fill_rect(LAYER_SPRITE, 0, 0, 64, SI_HUD_H, TRANSPARENT);
  text_draw(LAYER_SPRITE, 1, 1, score, COLOR_WHITE, 1);
  for (int i = 0; i < si_lives && i < SI_START_LIVES; i++)
    si_draw_sprite(siLifeIcon, 58 - i * 6, 2, SI_LIFE_W, SI_LIFE_H);
}

/* Todo lo que va en la capa de sprites, en orden de abajo hacia arriba. */
enum { SI_DRAW_NONE, SI_DRAW_SPRITE, SI_DRAW_NUMBER, SI_DRAW_BANNER };
enum {
  SI_OBJ_ALIENS = 0,
  SI_OBJ_SAUCER = SI_OBJ_ALIENS + SI_ROWS * SI_COLS,
  SI_OBJ_EXPLOSIONS,
  SI_OBJ_SHIP = SI_OBJ_EXPLOSIONS + SI_EXPLOSIONS,
  SI_OBJ_SHOT,
  SI_OBJ_ALIEN_SHOTS,
  SI_OBJ_BANNER = SI_OBJ_ALIEN_SHOTS + SI_ALIEN_SHOTS,
  SI_OBJECTS
};

/* Campos chicos a proposito: el programa tiene poca RAM. */
typedef struct {
  const uint16_t *sprite;
  int16_t number; /* puntos del ovni (SI_DRAW_NUMBER) u oleada (BANNER) */
  int8_t x, y;    /* el ovni entra desde x = -9 */
  uint8_t w, h, kind;
} SiDraw;

typedef struct {
  int8_t x, y;
  uint8_t w, h;
} SiRect;

static SiDraw si_drawn[SI_OBJECTS]; /* lo que hay en pantalla ahora */

static void si_set_sprite(SiDraw *d, const uint16_t *sprite, int x, int y,
                          int w, int h) {
  d->kind = SI_DRAW_SPRITE;
  d->sprite = sprite;
  d->x = (int8_t)x, d->y = (int8_t)y, d->w = (uint8_t)w, d->h = (uint8_t)h;
}

static void si_set_number(SiDraw *d, int value, int x, int y) {
  char text[6] = "";
  font3x5_append_number(text, (uint16_t)value);
  int w = font3x5_width(text);
  d->kind = SI_DRAW_NUMBER;
  d->number = (int16_t)value;
  d->x = (int8_t)(x < 0 ? 0 : x > 64 - w ? 64 - w : x);
  d->y = (int8_t)y, d->w = (uint8_t)w, d->h = FONT3X5_H;
}

/* Lo que deberia verse segun el estado de la partida. */
static void si_build(SiDraw now[SI_OBJECTS]) {
  for (int i = 0; i < SI_OBJECTS; i++) {
    now[i].kind = SI_DRAW_NONE;
    now[i].sprite = 0;
    now[i].number = 0;
    now[i].x = now[i].y = now[i].w = now[i].h = 0;
  }
  const SiFormation *f = &si_aliens;
  for (int r = 0; r < SI_ROWS; r++)
    for (int c = 0; c < SI_COLS; c++)
      if (f->alive[r][c])
        si_set_sprite(&now[SI_OBJ_ALIENS + r * SI_COLS + c],
                      si_alien_sprites[si_row_kind[r]][f->frame],
                      f->x + c * SI_PITCH_X, f->y + r * SI_PITCH_Y, SI_ALIEN_W,
                      SI_ALIEN_H);
  if (si_saucer.active)
    si_set_sprite(&now[SI_OBJ_SAUCER], siUfo, si_saucer.x, SI_SAUCER_Y,
                  SI_SAUCER_W, SI_SAUCER_H);
  for (int i = 0; i < SI_EXPLOSIONS; i++) {
    const SiExplosion *e = &si_explosions[i];
    if (!e->timer)
      continue;
    if (e->points)
      si_set_number(&now[SI_OBJ_EXPLOSIONS + i], e->points, e->x, e->y);
    else
      si_set_sprite(&now[SI_OBJ_EXPLOSIONS + i], siAlienExplosion, e->x, e->y,
                    SI_ALIEN_W, SI_ALIEN_H);
  }
  if (si_phase == SI_DYING || (si_phase == SI_ENDING && si_lives == 0)) {
    const uint16_t *boom =
        (si_steps >> 3) & 1 ? siPlayerExplosion2 : siPlayerExplosion1;
    si_set_sprite(&now[SI_OBJ_SHIP], boom, si_ship_x, SI_SHIP_Y, SI_SHIP_W,
                  SI_SHIP_H);
  } else {
    si_set_sprite(&now[SI_OBJ_SHIP], siPlayer, si_ship_x, SI_SHIP_Y,
                  SI_SHIP_W, SI_SHIP_H);
  }
  if (si_shot.active)
    si_set_sprite(&now[SI_OBJ_SHOT], siPlayerBullet, si_shot.x, si_shot.y, 1,
                  SI_SHOT_H);
  const uint16_t *bullet = (si_steps >> 2) & 1 ? siAlienBullet2 : siAlienBullet1;
  for (int i = 0; i < SI_ALIEN_SHOTS; i++)
    if (si_alien_shots[i].active)
      si_set_sprite(&now[SI_OBJ_ALIEN_SHOTS + i], bullet, si_alien_shots[i].x,
                    si_alien_shots[i].y, SI_ALIEN_SHOT_W, SI_ALIEN_SHOT_H);
  if (si_phase == SI_WAVE_INTRO) {
    SiDraw *d = &now[SI_OBJ_BANNER];
    d->kind = SI_DRAW_BANNER;
    d->number = (int16_t)si_wave;
    d->x = 0, d->y = 25, d->w = 64, d->h = 13;
  }
}

static void si_draw_object(const SiDraw *d) {
  char text[12] = "WAVE ";
  switch (d->kind) {
  case SI_DRAW_SPRITE:
    si_draw_sprite(d->sprite, d->x, d->y, d->w, d->h);
    break;
  case SI_DRAW_NUMBER:
    text[0] = 0;
    font3x5_append_number(text, (uint16_t)d->number);
    text_draw(LAYER_SPRITE, d->x, d->y, text, COLOR_WHITE, 1);
    break;
  case SI_DRAW_BANNER:
    fill_rect(LAYER_SPRITE, d->x, d->y, d->w, d->h, COLOR_BLACK);
    font3x5_append_number(text, (uint16_t)d->number);
    text_draw_centered(LAYER_SPRITE, d->y + 2, text, COLOR_WHITE, 2);
    break;
  }
}

static int si_same(const SiDraw *a, const SiDraw *b) {
  return a->kind == b->kind && a->x == b->x && a->y == b->y && a->w == b->w &&
         a->h == b->h && a->sprite == b->sprite && a->number == b->number;
}

static SiRect si_rect(const SiDraw *d) {
  SiRect r = {d->x, d->y, d->w, d->h};
  return r;
}

static int si_touches(const SiDraw *d, const SiRect rects[], int n) {
  for (int i = 0; i < n; i++)
    if (si_overlaps(d->x, d->y, d->w, d->h, rects[i].x, rects[i].y,
                    rects[i].w, rects[i].h))
      return 1;
  return 0;
}

/* Borra lo que cambio y pinta lo nuevo. Lo que no cambio solo se repinta si
 * quedo debajo de algo borrado o de algo que se acaba de pintar encima. */
static void si_draw_changes(void) {
  static SiDraw now[SI_OBJECTS];
  SiRect touched[2 * SI_OBJECTS];
  int n = 0;
  si_build(now);
  for (int i = 0; i < SI_OBJECTS; i++)
    if (si_drawn[i].kind != SI_DRAW_NONE && !si_same(&si_drawn[i], &now[i])) {
      fill_rect(LAYER_SPRITE, si_drawn[i].x, si_drawn[i].y, si_drawn[i].w,
                si_drawn[i].h, TRANSPARENT);
      touched[n++] = si_rect(&si_drawn[i]);
    }
  for (int i = 0; i < SI_OBJECTS; i++)
    if (now[i].kind != SI_DRAW_NONE &&
        (!si_same(&si_drawn[i], &now[i]) || si_touches(&now[i], touched, n))) {
      si_draw_object(&now[i]);
      touched[n++] = si_rect(&now[i]);
    }
  for (int i = 0; i < SI_OBJECTS; i++)
    si_drawn[i] = now[i];
}

static void si_draw_all(void) {
  draw_background(siField);
  for (int s = 0; s < SI_SHIELDS; s++) {
    si_draw_shield(s);
    si_shield_dirty[s] = 0;
  }
  cleanLayer(LAYER_SPRITE);
  for (int i = 0; i < SI_OBJECTS; i++)
    si_drawn[i].kind = SI_DRAW_NONE;
  si_draw_changes();
  si_draw_hud();
}

/* ------------------------------------------------------ funciones GameOps */

uint32_t si_get_score(void) {
  return (uint32_t)si_score;
}

void si_set_controller_state(uint8_t nes_buttons, uint8_t ps2_buttons) {
  si_nes_buttons = nes_buttons;
  si_ps2_buttons = ps2_buttons;
}

void si_init(GameMode mode) {
  (void)mode; /* todos los modos se juegan como 1 PLAYER por ahora */
  pantallas_evento(PANT_APAGAR);
  si_nes_buttons = 0;
  si_ps2_buttons = 0;
  si_wave = 1;
  si_lives = SI_START_LIVES;
  si_score = 0;
  si_phase = SI_PLAYING;
  si_steps = 0;
  si_alien_shot_timer = 0;
  si_fire_request = 0;
  si_elapsed_ms = 0;
  si_rng ^= (uint32_t)milliseconds(); /* otra partida, otro azar */
  if (si_rng == 0)
    si_rng = 1; /* xorshift no sale nunca del cero */
  si_start_wave();
  si_needs_full_render = 1;
  si_changed = 0;
  si_hud_changed = 0;
}

int si_input(int key) {
  switch (key) {
  case BTN_START:
    return GAME_REQ_PAUSE;
  case BTN_B: /* como en Pong: B vuelve al menu de modos */
    return GAME_EXIT_MODE;
  case BTN_A:
  case BTN_UP:
    si_fire_request = 1; /* por si se suelta antes del siguiente paso */
    break;
  }
  return GAME_OK;
}

int si_tick(void) {
  kubix_led_space_update((unsigned)si_lives, (unsigned)si_wave);
  si_elapsed_ms += SI_TICK_MS;
  while (si_elapsed_ms >= SI_STEP_MS) {
    si_elapsed_ms -= SI_STEP_MS;
    si_changed = 1;
    if (si_phase == SI_ENDING) { /* se ve el final un momento */
      if (--si_phase_timer == 0) {
        pantallas_evento(PANT_CALAVERA);
        kubix_led_game_over();
        return GAME_REQ_OVER;
      }
      continue;
    }
    if (si_step()) {
      si_phase = SI_ENDING;
      si_phase_timer = SI_ENDING_STEPS;
    }
  }
  return GAME_DIRTY;
}

void si_render(void) {
  if (si_needs_full_render) {
    si_draw_all();
    si_needs_full_render = 0;
    si_changed = 0;
    si_hud_changed = 0;
    return;
  }
  if (!si_changed)
    return;
  si_changed = 0;
  for (int s = 0; s < SI_SHIELDS; s++)
    if (si_shield_dirty[s]) {
      si_draw_shield(s);
      si_shield_dirty[s] = 0;
    }
  si_draw_changes();
  if (si_hud_changed) {
    si_draw_hud();
    si_hud_changed = 0;
  }
}

void si_mode_menu(void) {
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(siMenu);
}

void si_pause(void) {
  /* La pausa limpia las dos capas: al volver se redibuja todo. */
  si_needs_full_render = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(siPause); /* A RESUME, B QUIT */
}

void si_over(void) {
  char score[12] = "SCORE ";
  font3x5_append_number(score, (uint16_t)si_score);
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  draw_background(siGameOver); /* A RETRY, B QUIT */
  text_draw_centered(LAYER_SPRITE, SI_SCORE_BAND_Y, score, COLOR_WHITE, 1);
}
