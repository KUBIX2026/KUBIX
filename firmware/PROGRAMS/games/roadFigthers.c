/* Road Fighter para el panel HUB75. Carrera de 200 m contra el reloj, con las
 * reglas y los dibujos de software_juegos/roadFighter (version de PC).
 * Controles: arriba acelera, abajo frena, izquierda/derecha cambia de carril.
 *
 * La carretera va en la capa de fondo y no cambia. Las cercas, las lineas, los
 * autos y el marcador se componen fila por fila y solo se envian al panel los
 * pixeles que cambiaron, sin guardar copias de la pantalla. */
#include "roadFigthers.h"

enum {
  RF_CAR_W = 8,
  RF_CAR_H = 12,
  RF_PLAYER_Y = 50,
  RF_PLAYER_MIN_Y = 64 - RF_CAR_H - 5,
  RF_LANES = 4,
  RF_TRAFFIC = 18,
  RF_MAX_SPEED = 10,
  RF_TRAFFIC_SPEED = 3,
  RF_GOAL_M = 200,
  RF_UNITS_PER_M = 60,
  RF_UNITS_PER_PX = 15,
  RF_AFTER_GOAL = (64 + 21) * RF_UNITS_PER_PX,
  RF_GOAL_UNITS = RF_GOAL_M * RF_UNITS_PER_M,
  RF_STEP_MS = 30, /* el juego de PC avanza cada 30 ms */
  RF_MAX_LAG_MS = 300, /* tras una pausa no se recupera de golpe */
  RF_FINISH_STEPS = 60
};

typedef struct {
  uint8_t kind, percent, lane, hit;
  int16_t y;
  uint16_t pos;
} RfCar;

enum { RF_BLUE, RF_YELLOW, RF_TRUCK };

static const uint16_t *const rf_sprites[3] = {rf_BlueCar, rf_YellowCar,
                                              rf_Truck};
static const uint8_t rf_widths[3] = {8, 8, 9};
static const uint8_t rf_heights[3] = {12, 12, 21};
static const uint8_t rf_lane_x[RF_LANES] = {5, 14, 23, 32};

/* {tipo, porcentaje del recorrido, carril} */
static const uint8_t rf_template[RF_TRAFFIC][3] = {
    {RF_BLUE, 5, 0},    {RF_YELLOW, 10, 2}, {RF_TRUCK, 15, 1},
    {RF_YELLOW, 20, 0}, {RF_BLUE, 25, 2},   {RF_BLUE, 30, 1},
    {RF_TRUCK, 35, 0},  {RF_YELLOW, 40, 2}, {RF_BLUE, 45, 1},
    {RF_BLUE, 50, 0},   {RF_TRUCK, 55, 2},  {RF_YELLOW, 60, 1},
    {RF_BLUE, 65, 0},   {RF_BLUE, 70, 2},   {RF_TRUCK, 75, 1},
    {RF_YELLOW, 80, 0}, {RF_BLUE, 85, 2},   {RF_BLUE, 90, 1}};

static struct {
  int player_x, player_y;
  uint32_t velocity; /* milesimas */
  uint32_t velocity_sum;
  uint32_t move_rem, dist_rem;
  uint32_t distance; /* unidades */
  uint32_t elapsed_ms;
  int scroll;
  int crash_timer;
  int finished, finish_timer;
  int engine_wait;
  int accumulator;
  uint32_t last_ms;
  RfCar traffic[RF_TRAFFIC];
} rf;

static uint32_t rf_best_s;
static int rf_full;

void roadF_init(GameMode mode) {
  (void)mode;
  rf.player_x = rf_lane_x[1];
  rf.player_y = RF_PLAYER_Y;
  rf.velocity = 0;
  rf.velocity_sum = 0;
  rf.move_rem = 0;
  rf.dist_rem = 0;
  rf.distance = 0;
  rf.elapsed_ms = 0;
  rf.scroll = 0;
  rf.crash_timer = 0;
  rf.finished = 0;
  rf.finish_timer = 0;
  rf.engine_wait = 0;
  rf.accumulator = 0;
  rf.last_ms = (uint32_t)milliseconds();
  for (int i = 0; i < RF_TRAFFIC; i++) {
    RfCar *c = &rf.traffic[i];
    c->kind = rf_template[i][0];
    c->percent = rf_template[i][1];
    c->lane = rf_template[i][2];
    c->hit = 0;
    c->pos = (uint16_t)(RF_GOAL_UNITS * c->percent / 100);
    c->y = (int16_t)(RF_PLAYER_Y - c->pos / RF_UNITS_PER_PX);
  }
  rf_full = 1;
  sound_play(SFX_START);
}

int roadF_input(int key) {
  switch (key) {
  case BTN_START:
    return GAME_REQ_PAUSE;
  case BTN_B:
    return GAME_EXIT_MODE;
  }
  return GAME_OK;
}

static void rf_update_player(uint8_t pad) {
  int up = (pad & (1u << 4)) != 0, down = (pad & (1u << 5)) != 0;
  int left = (pad & (1u << 6)) != 0, right = (pad & (1u << 7)) != 0;

  if (left && !right)
    rf.player_x -= 4;
  if (right && !left)
    rf.player_x += 4;
  if (rf.player_x < rf_lane_x[0])
    rf.player_x = rf_lane_x[0];
  if (rf.player_x > rf_lane_x[RF_LANES - 1])
    rf.player_x = rf_lane_x[RF_LANES - 1];

  uint32_t previous = rf.velocity;
  if (up && !down) {
    rf.velocity += RF_STEP_MS * 3; /* 3 s hasta la maxima */
    if (rf.velocity > RF_MAX_SPEED * 1000u)
      rf.velocity = RF_MAX_SPEED * 1000u;
  } else if (down && !up) {
    rf.velocity = rf.velocity > RF_STEP_MS * 3 ? rf.velocity - RF_STEP_MS * 3 : 0;
  }

  rf.velocity_sum = previous + rf.velocity;
  uint32_t numerator = rf.move_rem + rf.velocity_sum * RF_STEP_MS;
  uint32_t pixels = numerator / 2000000u;
  rf.move_rem = numerator % 2000000u;
  rf.scroll = (rf.scroll + (int)pixels) & 63;

  uint32_t room = rf.player_y > RF_PLAYER_MIN_Y
                      ? (uint32_t)(rf.player_y - RF_PLAYER_MIN_Y)
                      : 0;
  rf.player_y -= (int)(pixels < room ? pixels : room);
}

static void rf_update_traffic(void) {
  int recovering = !rf.finished && rf.crash_timer > 0;
  if (!rf.finished && rf.crash_timer > 0)
    rf.crash_timer--;

  for (int i = 0; i < RF_TRAFFIC; i++) {
    RfCar *c = &rf.traffic[i];
    uint32_t end = RF_GOAL_UNITS + RF_AFTER_GOAL;
    if (c->pos < end) {
      uint32_t next = c->pos + RF_TRAFFIC_SPEED;
      c->pos = (uint16_t)(next > end ? end : next);
    }
    int32_t ahead = (int32_t)c->pos - (int32_t)rf.distance;
    c->y = (int16_t)(RF_PLAYER_Y - ahead / RF_UNITS_PER_PX);

    if (!rf.finished && !c->hit && !recovering) {
      int x = rf_lane_x[c->lane];
      if (rf.player_x < x + rf_widths[c->kind] && rf.player_x + RF_CAR_W > x &&
          rf.player_y < c->y + rf_heights[c->kind] &&
          rf.player_y + RF_CAR_H > c->y) {
        rf.crash_timer = 30;
        c->hit = 1;
        recovering = 1;
        sound_play(SFX_CRASH);
      }
    }
  }
}

static void rf_step(uint8_t pad) {
  if (!rf.finished) {
    rf.elapsed_ms += RF_STEP_MS;
    rf_update_player(pad);
    /* El motor late mas seguido cuanto mas rapido va el auto. */
    int speed = (int)((rf.velocity + 500) / 1000);
    if (speed > 0 && rf.crash_timer == 0 && --rf.engine_wait <= 0) {
      sound_play(SFX_ENGINE);
      rf.engine_wait = speed >= 9 ? 3 : 12 - speed;
    }
    rf.dist_rem += rf.velocity_sum * RF_STEP_MS * RF_UNITS_PER_PX;
    rf.distance += rf.dist_rem / 2000000u;
    rf.dist_rem %= 2000000u;
    if (rf.distance >= RF_GOAL_UNITS) {
      rf.distance = RF_GOAL_UNITS;
      rf.finished = 1;
      rf.finish_timer = RF_FINISH_STEPS;
      uint32_t seconds = rf.elapsed_ms / 1000;
      if (rf_best_s == 0 || seconds < rf_best_s)
        rf_best_s = seconds;
      sound_play(SFX_FINISH);
    }
  }
  rf_update_traffic();
}

/* Avanza segun el reloj, para que la carrera vaya a la misma velocidad aunque
 * dibujar un cuadro tarde mas que un paso. */
int roadF_tick(void) {
  uint32_t now = (uint32_t)milliseconds();
  uint32_t elapsed = now - rf.last_ms;
  rf.last_ms = now;
  rf.accumulator += elapsed > RF_MAX_LAG_MS ? RF_MAX_LAG_MS : (int)elapsed;
  if (rf.accumulator < RF_STEP_MS)
    return GAME_OK;

  uint8_t pad = pad_held();
  while (rf.accumulator >= RF_STEP_MS) {
    rf.accumulator -= RF_STEP_MS;
    if (rf.finished && --rf.finish_timer <= 0)
      return GAME_REQ_OVER;
    rf_step(pad);
  }
  return GAME_DIRTY;
}

/* ------------------------------------------------------------------ dibujo */

/* Lo que se ve en un cuadro. Guardando solo esto (unos 60 bytes) se puede
 * recomponer el cuadro anterior fila por fila, sin copias de la pantalla. */
typedef struct {
  uint8_t scroll, x, y, crashed, finished;
  uint16_t time, distance;
  int16_t car_y[RF_TRAFFIC];
} RfView;

static RfView rf_shown; /* lo que hay ahora en el panel */

static void rf_snapshot(RfView *v) {
  uint32_t seconds = rf.elapsed_ms / 1000;
  v->scroll = (uint8_t)rf.scroll;
  v->x = (uint8_t)rf.player_x;
  v->y = (uint8_t)rf.player_y;
  v->crashed = rf.crash_timer > 0;
  v->finished = (uint8_t)rf.finished;
  v->time = (uint16_t)(seconds / 60 * 100 + seconds % 60);
  v->distance = (uint16_t)(rf.distance / RF_UNITS_PER_M);
  for (int i = 0; i < RF_TRAFFIC; i++)
    v->car_y[i] = rf.traffic[i].y;
}

/* Pinta en `line` (la fila `row` de la pantalla) la parte del dibujo que le
 * toca. */
static void rf_blit_row(uint16_t *line, int row, const uint16_t *sprite, int x,
                        int y, int w, int h) {
  if (row < y || row >= y + h)
    return;
  const uint16_t *src = sprite + (row - y) * w;
  for (int col = 0; col < w; col++)
    if (x + col >= 0 && x + col < 64 && src[col] != TRANSPARENT)
      line[x + col] = src[col];
}

static void rf_text_row(uint16_t *line, int row, int x, int y,
                        const char *text, uint16_t color) {
  if (row < y || row >= y + FONT3X5_H)
    return;
  for (; *text; text++, x += FONT3X5_W + 1) {
    const uint8_t *rows = font3x5_glyph(*text);
    if (!rows)
      continue;
    for (int col = 0; col < FONT3X5_W; col++)
      if (rows[row - y] & (4 >> col))
        line[x + col] = color;
  }
}

/* Numero con ceros a la izquierda. */
static void rf_digits(char *out, uint32_t value, int digits) {
  out[digits] = 0;
  for (int i = digits - 1; i >= 0; i--) {
    out[i] = (char)('0' + value % 10);
    value /= 10;
  }
}

/* Solo se repinta lo que se mueve: recomponer las 64 filas en cada cuadro
 * tardaba casi un segundo ejecutando desde la flash. */
static uint8_t rf_anim[64]; /* columnas del fondo que cambian al desplazar */
static uint8_t rf_anim_n;

static inline uint16_t rf_scenery(int x, int y, int scroll) {
  int src = ((y - scroll) & 63) * 64 + x;
  return rf_roadLines[src] != TRANSPARENT ? rf_roadLines[src] : rf_fences[src];
}

static void rf_find_animated(void) {
  rf_anim_n = 0;
  for (int x = 0; x < 64; x++) {
    uint16_t first = rf_scenery(x, 0, 0);
    for (int y = 1; y < 64; y++)
      if (rf_scenery(x, y, 0) != first) {
        rf_anim[rf_anim_n++] = (uint8_t)x;
        break;
      }
  }
}

/* Vuelve a pintar un rectangulo con todo lo que le cae encima. */
static void rf_redraw(const RfView *v, int x0, int y0, int w, int h) {
  uint16_t line[64];
  char time[8], distance[8];
  int x1 = x0 + w, y1 = y0 + h;
  if (x0 < 0)
    x0 = 0;
  if (y0 < 0)
    y0 = 0;
  if (x1 > 64)
    x1 = 64;
  if (y1 > 64)
    y1 = 64;
  if (x0 >= x1 || y0 >= y1)
    return;
  rf_digits(time, v->time, 4);
  rf_digits(distance, v->distance, 3);

  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++)
      line[x] = rf_scenery(x, y, v->scroll);
    for (int i = 0; i < RF_TRAFFIC; i++) {
      int cy = v->car_y[i];
      int kind = rf.traffic[i].kind;
      if (y >= cy && y < cy + rf_heights[kind])
        rf_blit_row(line, y, rf_sprites[kind], rf_lane_x[rf.traffic[i].lane],
                    cy, rf_widths[kind], rf_heights[kind]);
    }
    if (v->crashed)
      rf_blit_row(line, y, rf_CarDestroyed, v->x + 1, v->y, 7, RF_CAR_H);
    else
      rf_blit_row(line, y, rf_RedCar, v->x, v->y, RF_CAR_W, RF_CAR_H);
    if (x1 > 45) {
      rf_text_row(line, y, 45, 5, time, COLOR_WHITE);
      rf_text_row(line, y, 48, 16, distance, COLOR_WHITE);
    }
    if (v->finished && y >= 30 && y < 37) {
      for (int x = 10; x < 39; x++)
        line[x] = COLOR_BLACK;
      rf_text_row(line, y, 13, 31, "FINISH", COLOR_YELLOW);
    }
    for (int x = x0; x < x1; x++)
      hub75_draw_pixel(LAYER_SPRITE, (uint8_t)x, (uint8_t)y, line[x]);
  }
}

void roadF_render(void) {
  RfView now;
  rf_snapshot(&now);

  if (rf_full) {
    rf_full = 0;
    draw_background(rf_SimplerRoad);
    cleanLayer(LAYER_SPRITE);
    rf_find_animated();
    rf_redraw(&now, 0, 0, 64, 64);
    rf_shown = now;
    return;
  }

  if (now.scroll != rf_shown.scroll)
    for (int i = 0; i < rf_anim_n; i++) {
      int x = rf_anim[i];
      for (int y = 0; y < 64; y++)
        if (rf_scenery(x, y, now.scroll) != rf_scenery(x, y, rf_shown.scroll))
          rf_redraw(&now, x, y, 1, 1);
    }
  sound_service();

  for (int i = 0; i < RF_TRAFFIC; i++) {
    int before = rf_shown.car_y[i], after = now.car_y[i];
    if (before == after)
      continue;
    int kind = rf.traffic[i].kind;
    int top = before < after ? before : after;
    int bottom = (before < after ? after : before) + rf_heights[kind];
    rf_redraw(&now, rf_lane_x[rf.traffic[i].lane], top, rf_widths[kind],
              bottom - top);
  }

  if (now.x != rf_shown.x || now.y != rf_shown.y ||
      now.crashed != rf_shown.crashed) {
    int left = now.x < rf_shown.x ? now.x : rf_shown.x;
    int right = (now.x < rf_shown.x ? rf_shown.x : now.x) + RF_CAR_W + 1;
    int top = now.y < rf_shown.y ? now.y : rf_shown.y;
    int bottom = (now.y < rf_shown.y ? rf_shown.y : now.y) + RF_CAR_H;
    rf_redraw(&now, left, top, right - left, bottom - top);
  }
  if (now.time != rf_shown.time)
    rf_redraw(&now, 45, 5, 16, FONT3X5_H);
  if (now.distance != rf_shown.distance)
    rf_redraw(&now, 48, 16, 12, FONT3X5_H);
  if (now.finished != rf_shown.finished)
    rf_redraw(&now, 10, 30, 29, 7);
  rf_shown = now;
}

void roadF_mode_menu(void) {
  cleanLayer(LAYER_SPRITE);
  draw_background(roadFighterStart64x64);
}

void roadF_pause(void) {
  rf_full = 1;
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  text_draw_centered(LAYER_SPRITE, 14, "PAUSE", COLOR_YELLOW, 2);
  text_draw_centered(LAYER_SPRITE, 36, "A RESUME", COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 45, "B QUIT", COLOR_WHITE, 1);
}

void roadF_over(void) {
  char time[12] = "TIME ";
  char best[12] = "BEST ";
  uint32_t seconds = rf.elapsed_ms / 1000;
  rf_digits(time + 5, seconds / 60 * 100 + seconds % 60, 4);
  rf_digits(best + 5, rf_best_s / 60 * 100 + rf_best_s % 60, 4);
  cleanLayer(LAYER_BG);
  cleanLayer(LAYER_SPRITE);
  text_draw_centered(LAYER_SPRITE, 8, "FINISH", COLOR_YELLOW, 2);
  text_draw_centered(LAYER_SPRITE, 30, time, COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 39, best, COLOR_CYAN, 1);
  text_draw_centered(LAYER_SPRITE, 50, "A AGAIN", COLOR_WHITE, 1);
  text_draw_centered(LAYER_SPRITE, 57, "B MENU", COLOR_WHITE, 1);
}
