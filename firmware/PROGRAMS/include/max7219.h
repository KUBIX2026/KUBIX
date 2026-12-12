/* MAX7219 auxiliary 8x32 LED matrix - KUBIX.
 * Include this header normally in game source files.
 * Define KUBIX_MAX7219_IMPLEMENTATION before including it in exactly one
 * translation unit (e.g. main.c, before the game includes).
 * Call kubix_led_init() once, kubix_led_service() frequently in main loop,
 * and kubix_led_menu() when returning to the menu. Call events outside ISR.
 * Requires cycles() from LIBFEMTORV32 and libgcc at link time.
 * CPU clock default: 27 MHz. Requires initialized static data / BSS.
 * The arrays are constants; their physical placement depends on linker.
 * No explicit Flash access. MMIO base must match integrated SoC.
 */
#ifndef KUBIX_MAX7219_H
#define KUBIX_MAX7219_H
#include <stdint.h>

/* MMIO definitions specific to MAX7219; no shared header changes needed. */
#define KUBIX_MAX7219_BASE 0x004A0000u
#define KUBIX_MAX7219_DATA_LO (KUBIX_MAX7219_BASE + 0x00u)
#define KUBIX_MAX7219_DATA_HI (KUBIX_MAX7219_BASE + 0x04u)
#define KUBIX_MAX7219_CONTROL (KUBIX_MAX7219_BASE + 0x08u)
#define KUBIX_MAX7219_STATUS (KUBIX_MAX7219_BASE + 0x0Cu)
#define KUBIX_MAX7219_START (1u << 0)
#define KUBIX_MAX7219_BUSY (1u << 0)
#define KUBIX_MAX7219_INIT_DONE (1u << 1)
#define KUBIX_MAX7219_DONE (1u << 2)

/* Public game API */


/* Interfaz de alto nivel KUBIX. Llamar desde main/juegos, no desde ISR.
 * Un solo juego activo. Los parametros son los valores reales de la partida. */
void kubix_led_init(void);                 /* una vez al arranque */
void kubix_led_service(void);              /* cada vuelta del bucle principal */
void kubix_led_menu(void);                 /* al regresar al menu */

/* Cada start reinicia el estado visual y elimina eventos anteriores. */
void kubix_led_pong_start(unsigned left, unsigned right);
void kubix_led_pong_score(unsigned left, unsigned right);
void kubix_led_pong_goal(unsigned left, unsigned right);

void kubix_led_snake_start(unsigned length, unsigned apples);
void kubix_led_snake_update(unsigned length, unsigned apples);
void kubix_led_snake_apple(unsigned length, unsigned apples);

void kubix_led_space_start(unsigned lives, unsigned level);
void kubix_led_space_update(unsigned lives, unsigned level);
void kubix_led_space_enemy(unsigned lives, unsigned level);
void kubix_led_space_wave(unsigned lives, unsigned level);
void kubix_led_space_life_lost(unsigned lives, unsigned level);

void kubix_led_breakout_start(unsigned lives, unsigned level);
void kubix_led_breakout_update(unsigned lives, unsigned level);
void kubix_led_breakout_level(unsigned lives, unsigned level);
void kubix_led_breakout_life_lost(unsigned lives, unsigned level);

void kubix_led_tetris_start(uint32_t score);
void kubix_led_tetris_intro(void);
void kubix_led_tetris_score(uint32_t score);
void kubix_led_tetris_lines(uint32_t score);
void kubix_led_tetris_level(uint32_t score);

/* Tiempo en segundos, velocidad entera, combustible 0..100 %. */
void kubix_led_road_start(unsigned seconds, unsigned speed, unsigned fuel_pct);
void kubix_led_road_update(unsigned seconds, unsigned speed, unsigned fuel_pct);
void kubix_led_road_crash(void);           /* choque no terminal */
void kubix_led_road_crash_end(void);       /* choque terminal */
void kubix_led_road_finish(void);
void kubix_led_road_timeout(void);
void kubix_led_road_no_fuel(void);

/* Eventos comunes. Win/game_over quedan hasta el siguiente start/menu. */
void kubix_led_win(void);
void kubix_led_game_over(void);
void kubix_led_record(void);
void kubix_led_hit(void);
void kubix_led_miss(void);


/* Low-level graphics API */
typedef enum {
    MAX7219_EVT_GOAL, MAX7219_EVT_SNAKE_LOSE, MAX7219_EVT_HIT,
    MAX7219_EVT_MISS, MAX7219_EVT_WIN, MAX7219_EVT_GALAGA_LOSE,
    MAX7219_EVT_NEW_WAVE, MAX7219_EVT_FINISH, MAX7219_EVT_CRASH,
    MAX7219_EVT_TIMEOUT, MAX7219_EVT_FUEL, MAX7219_EVT_RECORD,
    MAX7219_EVT_TETRIS, MAX7219_EVT_LEVEL, MAX7219_EVT_LINE,
    MAX7219_EVT_MENU, MAX7219_EVT_APPLE, MAX7219_EVT_ALIEN
} max7219_event_t;
/* Call once at boot, or to reset display state at game change. */
void max7219_init(void);
void max7219_clear(void);
void max7219_pixel(unsigned x, unsigned y, int on);
void max7219_show_image(const uint8_t image[8][4]);
void max7219_show_text(const char *text); /* max 8 characters, uppercase */
void max7219_show_number(uint32_t score); /* 0..99999999 */
void max7219_show_score(unsigned left, unsigned right); /* 0..99 each */
void max7219_snake(unsigned length, unsigned apples);
void max7219_galaga(unsigned lives, unsigned level);
void max7219_breakout(unsigned lives, unsigned level);
void max7219_road_time(unsigned seconds);
void max7219_road_speed(unsigned speed, unsigned fuel_percent);
void max7219_road_update(unsigned seconds, unsigned speed, unsigned fuel_percent, uint32_t now_ms);
/* duration_ms=0: stays until cleared; timed events cannot replace a persistent one. */
void max7219_show_event(max7219_event_t event, uint32_t now_ms, uint32_t duration_ms);
void max7219_clear_event(void);
/* Call often from the main loop. At most one row per call; no busy wait. */
void max7219_service(uint32_t now_ms);

#endif /* KUBIX_MAX7219_H */

#if defined(KUBIX_MAX7219_IMPLEMENTATION) && !defined(KUBIX_MAX7219_IMPLEMENTED)
#define KUBIX_MAX7219_IMPLEMENTED

/* Original bitmaps */
/* 8 rows, 4 bytes left to right, bit 7 = leftmost pixel. */
static const uint8_t kubix_max7219_private_img_goal[8][4] = {
    {0xE8, 0x7D, 0xE4, 0x55}, /* ###.#....#####.####..#...#.#.#.# */
    {0xF2, 0x41, 0x24, 0x55}, /* ####..#..#.....#..#..#...#.#.#.# */
    {0xE1, 0x41, 0x24, 0x55}, /* ###....#.#.....#..#..#...#.#.#.# */
    {0xF4, 0x41, 0x24, 0x55}, /* ####.#...#.....#..#..#...#.#.#.# */
    {0xF8, 0x5D, 0x24, 0x55}, /* #####....#.###.#..#..#...#.#.#.# */
    {0xC0, 0x45, 0x24, 0x55}, /* ##.......#...#.#..#..#...#.#.#.# */
    {0xE8, 0x45, 0x24, 0x00}, /* ###.#....#...#.#..#..#.......... */
    {0xF2, 0x7D, 0xE7, 0x55}, /* ####..#..#####.####..###.#.#.#.# */
};
static const uint8_t kubix_max7219_private_img_snake_lose[8][4] = {
    {0x7C, 0xAE, 0xA0, 0x00}, /* .#####..#.#.###.#.#............. */
    {0x92, 0x4A, 0xA0, 0x00}, /* #..#..#..#..#.#.#.#............. */
    {0x92, 0x4E, 0xE0, 0x00}, /* #..#..#..#..###.###............. */
    {0xFE, 0x00, 0x13, 0xB6}, /* #######............#..###.##.##. */
    {0x54, 0x00, 0x12, 0xA4}, /* .#.#.#.............#..#.#.#..#.. */
    {0x00, 0x00, 0x12, 0xB6}, /* ...................#..#.#.##.##. */
    {0xAA, 0x00, 0x12, 0x94}, /* #.#.#.#............#..#.#..#.#.. */
    {0x7C, 0x00, 0x1B, 0xB6}, /* .#####.............##.###.##.##. */
};
static const uint8_t kubix_max7219_private_img_hit[8][4] = {
    {0xE2, 0x24, 0xB8, 0x97}, /* ###...#...#..#..#.###...#..#.### */
    {0xD4, 0x24, 0x90, 0x05}, /* ##.#.#....#..#..#..#.........#.# */
    {0xE8, 0x24, 0x90, 0x1F}, /* ###.#.....#..#..#..#.......##### */
    {0xE2, 0x24, 0x91, 0x2B}, /* ###...#...#..#..#..#...#..#.#.## */
    {0xD0, 0x3C, 0x90, 0x07}, /* ##.#......####..#..#.........### */
    {0xE4, 0x24, 0x90, 0x0B}, /* ###..#....#..#..#..#........#.## */
    {0xE0, 0x24, 0x90, 0x5F}, /* ###.......#..#..#..#.....#.##### */
    {0xD2, 0x24, 0x91, 0x0D}, /* ##.#..#...#..#..#..#...#....##.# */
};
static const uint8_t kubix_max7219_private_img_miss[8][4] = {
    {0x81, 0x22, 0xB6, 0x81}, /* #......#..#...#.#.##.##.#......# */
    {0x42, 0x36, 0xA4, 0x42}, /* .#....#...##.##.#.#..#...#....#. */
    {0x24, 0x2A, 0xA4, 0x24}, /* ..#..#....#.#.#.#.#..#....#..#.. */
    {0x18, 0x22, 0xB6, 0x18}, /* ...##.....#...#.#.##.##....##... */
    {0x18, 0x22, 0x92, 0x18}, /* ...##.....#...#.#..#..#....##... */
    {0x24, 0x22, 0x92, 0x24}, /* ..#..#....#...#.#..#..#...#..#.. */
    {0x42, 0x22, 0x92, 0x42}, /* .#....#...#...#.#..#..#..#....#. */
    {0x81, 0x22, 0xB6, 0x81}, /* #......#..#...#.#.##.##.#......# */
};
static const uint8_t kubix_max7219_private_img_win[8][4] = {
    {0x00, 0x57, 0x50, 0x00}, /* .........#.#.###.#.#............ */
    {0x7E, 0x25, 0x50, 0x00}, /* .######...#..#.#.#.#............ */
    {0xBD, 0x27, 0x70, 0x00}, /* #.####.#..#..###.###............ */
    {0xBD, 0x00, 0x08, 0xAE}, /* #.####.#............#...#.#.###. */
    {0x7E, 0x00, 0x08, 0xAA}, /* .######.............#...#.#.#.#. */
    {0x18, 0x00, 0x08, 0xAA}, /* ...##...............#...#.#.#.#. */
    {0x3C, 0x00, 0x0A, 0xAA}, /* ..####..............#.#.#.#.#.#. */
    {0x7E, 0x00, 0x05, 0x2A}, /* .######..............#.#..#.#.#. */
};
static const uint8_t kubix_max7219_private_img_galaga_lose[8][4] = {
    {0x00, 0xAE, 0xA0, 0x00}, /* ........#.#.###.#.#............. */
    {0x10, 0x4A, 0xA0, 0x00}, /* ...#.....#..#.#.#.#............. */
    {0x38, 0x4E, 0xE0, 0x00}, /* ..###....#..###.###............. */
    {0x7C, 0x00, 0x13, 0xB6}, /* .#####.............#..###.##.##. */
    {0xFE, 0x00, 0x12, 0xA4}, /* #######............#..#.#.#..#.. */
    {0xD6, 0x00, 0x12, 0xB6}, /* ##.#.##............#..#.#.##.##. */
    {0x82, 0x00, 0x12, 0x94}, /* #.....#............#..#.#..#.#.. */
    {0x00, 0x00, 0x1B, 0xB6}, /* ...................##.###.##.##. */
};
static const uint8_t kubix_max7219_private_img_wave[8][4] = {
    {0xAE, 0x89, 0x12, 0x57}, /* #.#.###.#...#..#...#..#..#.#.### */
    {0xA8, 0x89, 0x15, 0x54}, /* #.#.#...#...#..#...#.#.#.#.#.#.. */
    {0xE8, 0x89, 0x15, 0x54}, /* ###.#...#...#..#...#.#.#.#.#.#.. */
    {0xEC, 0xA9, 0x57, 0x56}, /* ###.##..#.#.#..#.#.#.###.#.#.##. */
    {0xE8, 0xA9, 0x55, 0x54}, /* ###.#...#.#.#..#.#.#.#.#.#.#.#.. */
    {0xA8, 0xA9, 0x55, 0x54}, /* #.#.#...#.#.#..#.#.#.#.#.#.#.#.. */
    {0xAE, 0x50, 0xA5, 0x27}, /* #.#.###..#.#....#.#..#.#..#..### */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_finish[8][4] = {
    {0xD4, 0x8B, 0x72, 0x2B}, /* ##.#.#..#...#.##.###..#...#.#.## */
    {0xAA, 0xDA, 0x25, 0x55}, /* #.#.#.#.##.##.#...#..#.#.#.#.#.# */
    {0xD4, 0xAA, 0x25, 0x2B}, /* ##.#.#..#.#.#.#...#..#.#..#.#.## */
    {0xAA, 0x8A, 0x25, 0x55}, /* #.#.#.#.#...#.#...#..#.#.#.#.#.# */
    {0x80, 0x8B, 0x27, 0x01}, /* #.......#...#.##..#..###.......# */
    {0x80, 0x8A, 0x25, 0x01}, /* #.......#...#.#...#..#.#.......# */
    {0x80, 0x8A, 0x25, 0x01}, /* #.......#...#.#...#..#.#.......# */
    {0x80, 0x8B, 0x25, 0x01}, /* #.......#...#.##..#..#.#.......# */
};
static const uint8_t kubix_max7219_private_img_crash[8][4] = {
    {0x00, 0x00, 0x0A, 0xAD}, /* ....................#.#.#.#.##.# */
    {0x00, 0x00, 0x04, 0x47}, /* .....................#...#...### */
    {0xF6, 0x26, 0xAA, 0xA3}, /* ####.##...#..##.#.#.#.#.#.#...## */
    {0x85, 0x54, 0xA0, 0x09}, /* #....#.#.#.#.#..#.#.........#..# */
    {0x86, 0x56, 0xE7, 0xC5}, /* #....##..#.#.##.###..#####...#.# */
    {0x85, 0x72, 0xAA, 0xA3}, /* #....#.#.###..#.#.#.#.#.#.#...## */
    {0xF5, 0x56, 0xA3, 0x89}, /* ####.#.#.#.#.##.#.#...###...#..# */
    {0x00, 0x00, 0x00, 0x03}, /* ..............................## */
};
static const uint8_t kubix_max7219_private_img_time[8][4] = {
    {0xFE, 0x7C, 0x91, 0x35}, /* #######..#####..#..#...#..##.#.# */
    {0x44, 0x10, 0x9B, 0x25}, /* .#...#.....#....#..##.##..#..#.# */
    {0x28, 0x10, 0x95, 0x25}, /* ..#.#......#....#..#.#.#..#..#.# */
    {0x10, 0x10, 0x91, 0x35}, /* ...#.......#....#..#...#..##.#.# */
    {0x28, 0x10, 0x91, 0x25}, /* ..#.#......#....#..#...#..#..#.# */
    {0x44, 0x10, 0x91, 0x20}, /* .#...#.....#....#..#...#..#..... */
    {0xFE, 0x10, 0x91, 0x35}, /* #######....#....#..#...#..##.#.# */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_fuel[8][4] = {
    {0x78, 0x01, 0xAB, 0x40}, /* .####..........##.#.#.##.#...... */
    {0x48, 0x01, 0x2A, 0x40}, /* .#..#..........#..#.#.#..#...... */
    {0x78, 0x11, 0x2A, 0x40}, /* .####......#...#..#.#.#..#...... */
    {0x78, 0x39, 0xAB, 0x40}, /* .####.....###..##.#.#.##.#...... */
    {0x7A, 0x11, 0x2A, 0x40}, /* .####.#....#...#..#.#.#..#...... */
    {0x7E, 0x01, 0x3B, 0x60}, /* .######........#..###.##.##..... */
    {0x7E, 0x00, 0x00, 0x00}, /* .######......................... */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_record[8][4] = {
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x0C, 0xEE, 0xEC, 0xC0}, /* ....##..###.###.###.##..##...... */
    {0x0A, 0x88, 0xAA, 0xA0}, /* ....#.#.#...#...#.#.#.#.#.#..... */
    {0x0C, 0xC8, 0xAC, 0xA0}, /* ....##..##..#...#.#.##..#.#..... */
    {0x0A, 0x88, 0xAA, 0xA0}, /* ....#.#.#...#...#.#.#.#.#.#..... */
    {0x0A, 0xEE, 0xEA, 0xC0}, /* ....#.#.###.###.###.#.#.##...... */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_tetris[8][4] = {
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x0E, 0xEE, 0xCE, 0xE0}, /* ....###.###.###.##..###.###..... */
    {0x04, 0x84, 0xA4, 0x80}, /* .....#..#....#..#.#..#..#....... */
    {0x04, 0xC4, 0xC4, 0xE0}, /* .....#..##...#..##...#..###..... */
    {0x04, 0x84, 0xA4, 0x20}, /* .....#..#....#..#.#..#....#..... */
    {0x04, 0xE4, 0xAE, 0xE0}, /* .....#..###..#..#.#.###.###..... */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_level[8][4] = {
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x02, 0x3A, 0xBA, 0x00}, /* ......#...###.#.#.###.#......... */
    {0x02, 0x22, 0xA2, 0x00}, /* ......#...#...#.#.#...#......... */
    {0x02, 0x32, 0xB2, 0x00}, /* ......#...##..#.#.##..#......... */
    {0x02, 0x22, 0xA2, 0x00}, /* ......#...#...#.#.#...#......... */
    {0x03, 0xB9, 0x3B, 0x80}, /* ......###.###..#..###.###....... */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_line[8][4] = {
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x00, 0x8E, 0xAE, 0x00}, /* ........#...###.#.#.###......... */
    {0x00, 0x84, 0xE8, 0x00}, /* ........#....#..###.#........... */
    {0x00, 0x84, 0xEC, 0x00}, /* ........#....#..###.##.......... */
    {0x00, 0x84, 0xE8, 0x00}, /* ........#....#..###.#........... */
    {0x00, 0xEE, 0xAE, 0x00}, /* ........###.###.#.#.###......... */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_menu[8][4] = {
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x02, 0xAB, 0x3A, 0x80}, /* ......#.#.#.#.##..###.#.#....... */
    {0x02, 0xAA, 0x92, 0x80}, /* ......#.#.#.#.#.#..#..#.#....... */
    {0x03, 0x2B, 0x11, 0x00}, /* ......##..#.#.##...#...#........ */
    {0x02, 0xAA, 0x92, 0x80}, /* ......#.#.#.#.#.#..#..#.#....... */
    {0x02, 0xBB, 0x3A, 0x80}, /* ......#.#.###.##..###.#.#....... */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
    {0x00, 0x00, 0x00, 0x00}, /* ................................ */
};
static const uint8_t kubix_max7219_private_img_apple[8][4] = {
    {0x00, 0x01, 0x80, 0x00}, /* ...............##............... */
    {0x00, 0x02, 0x00, 0x00}, /* ..............#................. */
    {0x00, 0x01, 0x40, 0x00}, /* ...............#.#.............. */
    {0x00, 0x07, 0xE0, 0x00}, /* .............######............. */
    {0x00, 0x0F, 0xF0, 0x00}, /* ............########............ */
    {0x00, 0x0F, 0xF0, 0x00}, /* ............########............ */
    {0x00, 0x07, 0xE0, 0x00}, /* .............######............. */
    {0x00, 0x03, 0xC0, 0x00}, /* ..............####.............. */
};
static const uint8_t kubix_max7219_private_img_alien[8][4] = {
    {0x00, 0x02, 0x40, 0x00}, /* ..............#..#.............. */
    {0x00, 0x01, 0x80, 0x00}, /* ...............##............... */
    {0x00, 0x03, 0xC0, 0x00}, /* ..............####.............. */
    {0x00, 0x06, 0x60, 0x00}, /* .............##..##............. */
    {0x00, 0x0F, 0xF0, 0x00}, /* ............########............ */
    {0x00, 0x0B, 0xD0, 0x00}, /* ............#.####.#............ */
    {0x00, 0x08, 0x10, 0x00}, /* ............#......#............ */
    {0x00, 0x02, 0x40, 0x00}, /* ..............#..#.............. */
};

/* Original font */
static const uint8_t kubix_max7219_private_digits[][5] = {
    {7, 5, 5, 5, 7}, /* 0 */
    {2, 6, 2, 2, 7}, /* 1 */
    {7, 1, 7, 4, 7}, /* 2 */
    {7, 1, 7, 1, 7}, /* 3 */
    {5, 5, 7, 1, 1}, /* 4 */
    {7, 4, 7, 1, 7}, /* 5 */
    {7, 4, 7, 5, 7}, /* 6 */
    {7, 1, 2, 2, 2}, /* 7 */
    {7, 5, 7, 5, 7}, /* 8 */
    {7, 5, 7, 1, 7}, /* 9 */
};
static const uint8_t kubix_max7219_private_letters[][5] = {
    {2, 5, 7, 5, 5}, /* A */
    {6, 5, 6, 5, 6}, /* B */
    {7, 4, 4, 4, 7}, /* C */
    {6, 5, 5, 5, 6}, /* D */
    {7, 4, 6, 4, 7}, /* E */
    {7, 4, 6, 4, 4}, /* F */
    {7, 4, 5, 5, 7}, /* G */
    {5, 5, 7, 5, 5}, /* H */
    {7, 2, 2, 2, 7}, /* I */
    {1, 1, 1, 5, 7}, /* J */
    {5, 5, 6, 5, 5}, /* K */
    {4, 4, 4, 4, 7}, /* L */
    {5, 7, 7, 5, 5}, /* M */
    {5, 7, 7, 7, 5}, /* N */
    {7, 5, 5, 5, 7}, /* O */
    {7, 5, 7, 4, 4}, /* P */
    {7, 5, 5, 7, 1}, /* Q */
    {6, 5, 6, 5, 5}, /* R */
    {7, 4, 7, 1, 7}, /* S */
    {7, 2, 2, 2, 2}, /* T */
    {5, 5, 5, 5, 7}, /* U */
    {5, 5, 5, 5, 2}, /* V */
    {5, 5, 7, 7, 5}, /* W */
    {5, 5, 2, 5, 5}, /* X */
    {5, 5, 2, 2, 2}, /* Y */
    {7, 1, 2, 4, 7}, /* Z */
};

/* Graphics controller */
#ifdef MAX7219_HOST_TEST
extern uint32_t max7219_test_read(uint32_t address);
extern void max7219_test_write(uint32_t address, uint32_t value);
#define kubix_max7219_private_READ(a) max7219_test_read(a)
#define kubix_max7219_private_WRITE(a,v) max7219_test_write(a,v)
#else
#define kubix_max7219_private_READ(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define kubix_max7219_private_WRITE(a,v) (*(volatile uint32_t *)(uintptr_t)(a)=(v))
#endif
/* Logical coordinates: x=0 is left. By default the furthest IC is left.
 * Set MAX7219_REVERSE_MODULES or MAX7219_REVERSE_BITS to 1 after physical tests.
 * Per-module rotation, if necessary, requires a separate coordinate mapping. */
#ifndef MAX7219_REVERSE_MODULES
#define MAX7219_REVERSE_MODULES 0
#endif
#ifndef MAX7219_REVERSE_BITS
#define MAX7219_REVERSE_BITS 0
#endif
#ifndef MAX7219_REVERSE_ROWS
#define MAX7219_REVERSE_ROWS 0
#endif
static uint8_t kubix_max7219_private_normal[8][4], kubix_max7219_private_sent[8][4], kubix_max7219_private_valid_rows, kubix_max7219_private_cursor;
static const uint8_t (*kubix_max7219_private_overlay)[4];
static uint32_t kubix_max7219_private_event_start, kubix_max7219_private_event_duration, kubix_max7219_private_road_start;
static uint8_t kubix_max7219_private_road_started, kubix_max7219_private_road_page;
static void kubix_max7219_private_copy_image(uint8_t dest[8][4], const uint8_t src[8][4]) {
    for(unsigned y=0;y<8;y++) for(unsigned m=0;m<4;m++) dest[y][m]=src[y][m];
}
void max7219_clear(void) {
    for(unsigned y=0;y<8;y++) for(unsigned m=0;m<4;m++) kubix_max7219_private_normal[y][m]=0;
}
void max7219_init(void) {
    max7219_clear(); kubix_max7219_private_valid_rows=0; kubix_max7219_private_cursor=0; kubix_max7219_private_overlay=0;
    kubix_max7219_private_event_start=kubix_max7219_private_event_duration=kubix_max7219_private_road_start=0; kubix_max7219_private_road_started=kubix_max7219_private_road_page=0;
}
void max7219_pixel(unsigned x,unsigned y,int on) {
    if(x>=32 || y>=8) return;
    uint8_t bit=(uint8_t)(0x80u>>(x&7u));
    if(on) kubix_max7219_private_normal[y][x>>3]|=bit; else kubix_max7219_private_normal[y][x>>3]&=(uint8_t)~bit;
}
void max7219_show_image(const uint8_t image[8][4]) { kubix_max7219_private_copy_image(kubix_max7219_private_normal,image); }
static void kubix_max7219_private_glyph(unsigned x,unsigned y,unsigned w,const uint8_t *rows,unsigned h) {
    for(unsigned r=0;r<h;r++) for(unsigned c=0;c<w;c++)
        if(rows[r] & (1u<<(w-1-c))) max7219_pixel(x+c,y+r,1);
}
static void kubix_max7219_private_character(unsigned x,char c) {
    static const uint8_t dash[5]={0,0,7,0,0}, colon[5]={0,2,0,2,0}, excl[5]={2,2,2,0,2};
    const uint8_t *g=0;
    if(c>='0'&&c<='9') g=kubix_max7219_private_digits[c-'0'];
    else if(c>='A'&&c<='Z') g=kubix_max7219_private_letters[c-'A'];
    else if(c=='-') g=dash; else if(c==':') g=colon; else if(c=='!') g=excl;
    if(g) kubix_max7219_private_glyph(x,1,3,g,5);
}
static unsigned kubix_max7219_private_clamp(unsigned v,unsigned max) {return v>max?max:v;}
/* No division or modulo: RV32I has no hardware division. */
static void kubix_max7219_private_number(unsigned x,uint32_t n,unsigned count) {
    static const uint32_t power[]={1,10,100,1000,10000,100000,1000000,10000000};
    if(count<1||count>8) return;
    uint32_t max=count==8?99999999u:power[count]-1u;
    if(n>max)n=max;
    while(count){uint32_t p=power[--count];unsigned d=0;while(n>=p){n-=p;d++;} kubix_max7219_private_character(x,(char)('0'+d));x+=4;}
}
void max7219_show_text(const char *text) {
    unsigned n=0; while(n<8 && text[n])n++;
    max7219_clear(); if(!n)return;
    unsigned x=(32-(4*n-1))/2;
    for(unsigned i=0;i<n;i++)kubix_max7219_private_character(x+4*i,text[i]);
}
void max7219_show_number(uint32_t n) {
    unsigned k=1;uint32_t p=10;
    while(k<8 && n>=p){k++;p*=10;}
    max7219_clear();kubix_max7219_private_number((32-(4*k-1))/2,n,k);
}
void max7219_show_score(unsigned a,unsigned b) {
    max7219_clear();kubix_max7219_private_number(6,a,2);kubix_max7219_private_character(14,'-');kubix_max7219_private_number(18,b,2);
}
void max7219_snake(unsigned length,unsigned apples) {
    static const uint8_t m[5]={17,27,21,17,17};
    max7219_clear();kubix_max7219_private_character(0,'L');kubix_max7219_private_number(4,length,3);
    for(unsigned y=0;y<8;y++)max7219_pixel(16,y,1);
    kubix_max7219_private_glyph(18,1,5,m,5);kubix_max7219_private_number(24,apples,2);
}
void max7219_galaga(unsigned lives,unsigned level) {
    static const uint8_t heart[5]={10,31,31,14,4};
    max7219_clear();for(unsigned i=0;i<kubix_max7219_private_clamp(lives,3);i++)kubix_max7219_private_glyph(6*i,2,5,heart,5);
    kubix_max7219_private_character(18,'L');kubix_max7219_private_character(21,'V');kubix_max7219_private_number(25,level,2); /* right edge=31 */
}
void max7219_breakout(unsigned lives,unsigned level) {max7219_galaga(lives,level);}
void max7219_road_time(unsigned seconds) {
    static const uint8_t clock_face[8]={12,18,33,41,37,33,18,12};
    seconds=kubix_max7219_private_clamp(seconds,5999);unsigned min=0;while(seconds>=60){min++;seconds-=60;}
    max7219_clear();kubix_max7219_private_glyph(0,0,6,clock_face,8);kubix_max7219_private_number(10,min,2);kubix_max7219_private_character(18,':');kubix_max7219_private_number(22,seconds,2);
}
void max7219_road_speed(unsigned speed,unsigned fuel_percent) {
    static const uint8_t pump[6]={30,18,30,18,19,31};
    max7219_clear();kubix_max7219_private_character(0,'V');kubix_max7219_private_character(3,':');kubix_max7219_private_number(6,speed,3);
    for(unsigned y=0;y<8;y++)max7219_pixel(18,y,1);
    kubix_max7219_private_glyph(20,1,5,pump,6);
    fuel_percent=kubix_max7219_private_clamp(fuel_percent,100);
    unsigned bars=(fuel_percent>0)+(fuel_percent>33)+(fuel_percent>66);
    for(unsigned i=0;i<bars;i++) for(unsigned x=27;x<32;x++)max7219_pixel(x,5-i*2,1);
}
void max7219_road_update(unsigned seconds,unsigned speed,unsigned fuel_percent,uint32_t kubix_max7219_private_now_ms) {
    if(!kubix_max7219_private_road_started){kubix_max7219_private_road_started=1;kubix_max7219_private_road_start=kubix_max7219_private_now_ms;kubix_max7219_private_road_page=0;}
    if((uint32_t)(kubix_max7219_private_now_ms-kubix_max7219_private_road_start)>=2000u){kubix_max7219_private_road_start=kubix_max7219_private_now_ms;kubix_max7219_private_road_page^=1;}
    if(kubix_max7219_private_road_page)max7219_road_speed(speed,fuel_percent);else max7219_road_time(seconds);
}
static const uint8_t (*kubix_max7219_private_event_image(max7219_event_t e))[4] {
    switch(e){
    case MAX7219_EVT_GOAL:return kubix_max7219_private_img_goal;
    case MAX7219_EVT_SNAKE_LOSE:return kubix_max7219_private_img_snake_lose;
    case MAX7219_EVT_HIT:return kubix_max7219_private_img_hit;
    case MAX7219_EVT_MISS:return kubix_max7219_private_img_miss;
    case MAX7219_EVT_WIN:return kubix_max7219_private_img_win;
    case MAX7219_EVT_GALAGA_LOSE:return kubix_max7219_private_img_galaga_lose;
    case MAX7219_EVT_NEW_WAVE:return kubix_max7219_private_img_wave;
    case MAX7219_EVT_FINISH:return kubix_max7219_private_img_finish;
    case MAX7219_EVT_CRASH:return kubix_max7219_private_img_crash;
    case MAX7219_EVT_TIMEOUT:return kubix_max7219_private_img_time;
    case MAX7219_EVT_FUEL:return kubix_max7219_private_img_fuel;
    case MAX7219_EVT_RECORD:return kubix_max7219_private_img_record;
    case MAX7219_EVT_TETRIS:return kubix_max7219_private_img_tetris;
    case MAX7219_EVT_LEVEL:return kubix_max7219_private_img_level;
    case MAX7219_EVT_LINE:return kubix_max7219_private_img_line;
    case MAX7219_EVT_MENU:return kubix_max7219_private_img_menu;
    case MAX7219_EVT_APPLE:return kubix_max7219_private_img_apple;
    case MAX7219_EVT_ALIEN:return kubix_max7219_private_img_alien;
    default:return 0;
    }
}
void max7219_show_event(max7219_event_t e,uint32_t now,uint32_t duration) {
    const uint8_t (*p)[4]=kubix_max7219_private_event_image(e);if(!p)return;
    if(kubix_max7219_private_overlay && !kubix_max7219_private_event_duration && duration)return;
    kubix_max7219_private_overlay=p;kubix_max7219_private_event_start=now;kubix_max7219_private_event_duration=duration;
}
void max7219_clear_event(void){kubix_max7219_private_overlay=0;kubix_max7219_private_event_duration=0;}
static uint8_t kubix_max7219_private_physical_byte(const uint8_t *r,unsigned module) {
    uint8_t v=r[MAX7219_REVERSE_MODULES?3-module:module];
#if MAX7219_REVERSE_BITS
    v=(uint8_t)((v>>4)|(v<<4));v=(uint8_t)(((v&0xcc)>>2)|((v&0x33)<<2));v=(uint8_t)(((v&0xaa)>>1)|((v&0x55)<<1));
#endif
    return v;
}
void max7219_service(uint32_t now) {
    if(kubix_max7219_private_overlay && kubix_max7219_private_event_duration && (uint32_t)(now-kubix_max7219_private_event_start)>=kubix_max7219_private_event_duration)max7219_clear_event();
    uint32_t status=kubix_max7219_private_READ(KUBIX_MAX7219_STATUS);
    if(!(status&KUBIX_MAX7219_INIT_DONE)||(status&KUBIX_MAX7219_BUSY))return;
    const uint8_t (*image)[4]=kubix_max7219_private_overlay?kubix_max7219_private_overlay:(const uint8_t (*)[4])kubix_max7219_private_normal;
    for(unsigned i=0;i<8;i++){
        unsigned y=(kubix_max7219_private_cursor+i)&7u;const uint8_t *r=image[y];
        if((kubix_max7219_private_valid_rows&(1u<<y)) && kubix_max7219_private_sent[y][0]==r[0] && kubix_max7219_private_sent[y][1]==r[1] && kubix_max7219_private_sent[y][2]==r[2] && kubix_max7219_private_sent[y][3]==r[3])continue;
        uint32_t reg=MAX7219_REVERSE_ROWS?8-y:y+1;
        uint32_t a=(reg<<8)|kubix_max7219_private_physical_byte(r,0),b=(reg<<8)|kubix_max7219_private_physical_byte(r,1),c=(reg<<8)|kubix_max7219_private_physical_byte(r,2),d=(reg<<8)|kubix_max7219_private_physical_byte(r,3);
        kubix_max7219_private_WRITE(KUBIX_MAX7219_DATA_LO,(c<<16)|d);kubix_max7219_private_WRITE(KUBIX_MAX7219_DATA_HI,(a<<16)|b);kubix_max7219_private_WRITE(KUBIX_MAX7219_CONTROL,KUBIX_MAX7219_START);
        for(unsigned m=0;m<4;m++)kubix_max7219_private_sent[y][m]=r[m];
        kubix_max7219_private_valid_rows|=(uint8_t)(1u<<y);kubix_max7219_private_cursor=(uint8_t)((y+1)&7u);return;
    }
}

/* Game event API */

/* Reloj del SoC Tang Nano 9K. Independiente del FEMTORV32_FREQ=12
 * actual. Cambiar esta macro al compilar si cambia el reloj real de CPU. */
#ifndef KUBIX_LED_CPU_HZ
#define KUBIX_LED_CPU_HZ 27000000u
#endif
#if KUBIX_LED_CPU_HZ < 1000 || (KUBIX_LED_CPU_HZ % 1000) != 0
#error "KUBIX_LED_CPU_HZ debe ser multiplo positivo de 1000"
#endif
#ifndef KUBIX_LED_EVENT_MS
#define KUBIX_LED_EVENT_MS 1000u
#endif
#if KUBIX_LED_EVENT_MS == 0
#error "KUBIX_LED_EVENT_MS debe ser mayor que cero"
#endif
/* Funcion de LIBFEMTORV32. Requiere contador de ciclos de 64 bits. */
extern uint64_t cycles(void);

typedef enum { kubix_max7219_private_MENU, kubix_max7219_private_PONG_GAME, kubix_max7219_private_SNAKE_GAME, kubix_max7219_private_SPACE_GAME, kubix_max7219_private_BREAKOUT_GAME,
               kubix_max7219_private_TETRIS_GAME, kubix_max7219_private_ROAD_GAME } kubix_max7219_private_led_game_t;
static kubix_max7219_private_led_game_t kubix_max7219_private_active;
static unsigned kubix_max7219_private_ended;
static unsigned kubix_max7219_private_road_seconds, kubix_max7219_private_road_speed, kubix_max7219_private_road_fuel, kubix_max7219_private_road_dirty;
static uint32_t kubix_max7219_private_road_refresh;

static uint32_t kubix_max7219_private_now_ms(void) {
    return (uint32_t)(cycles() / (KUBIX_LED_CPU_HZ / 1000u));
}
static int kubix_max7219_private_playing(kubix_max7219_private_led_game_t game) { return kubix_max7219_private_active == game && !kubix_max7219_private_ended; }
static int kubix_max7219_private_in_game(void) { return kubix_max7219_private_active != kubix_max7219_private_MENU && !kubix_max7219_private_ended; }
static void kubix_max7219_private_start(kubix_max7219_private_led_game_t game) {
    max7219_init();
    kubix_max7219_private_active = game;
    kubix_max7219_private_ended = 0;
    kubix_max7219_private_road_dirty = 0;
}
static void kubix_max7219_private_event(max7219_event_t id) {
    if (kubix_max7219_private_in_game()) max7219_show_event(id, kubix_max7219_private_now_ms(), KUBIX_LED_EVENT_MS);
}
static void kubix_max7219_private_finish(max7219_event_t id) {
    if (!kubix_max7219_private_in_game()) return;
    max7219_show_event(id, kubix_max7219_private_now_ms(), 0);
    kubix_max7219_private_ended = 1;
}
static void kubix_max7219_private_finish_text(const char *s) {
    if (!kubix_max7219_private_in_game()) return;
    max7219_clear_event();
    max7219_show_text(s);
    kubix_max7219_private_ended = 1;
}
void kubix_led_menu(void) {
    kubix_max7219_private_start(kubix_max7219_private_MENU);
    max7219_show_text("KUBIX");
}
void kubix_led_init(void) { kubix_led_menu(); }
void kubix_led_service(void) {
    uint32_t now = kubix_max7219_private_now_ms();
    /* La alternancia de Road Fighter avanza aunque no cambien los datos. */
    if (kubix_max7219_private_playing(kubix_max7219_private_ROAD_GAME) && (kubix_max7219_private_road_dirty || (uint32_t)(now-kubix_max7219_private_road_refresh) >= 20u)) {
        max7219_road_update(kubix_max7219_private_road_seconds, kubix_max7219_private_road_speed, kubix_max7219_private_road_fuel, now);
        kubix_max7219_private_road_refresh = now;
        kubix_max7219_private_road_dirty = 0;
    }
    max7219_service(now);
}

void kubix_led_pong_start(unsigned left, unsigned right) {
    kubix_max7219_private_start(kubix_max7219_private_PONG_GAME); max7219_show_score(left, right);
}
void kubix_led_pong_score(unsigned left, unsigned right) {
    if (kubix_max7219_private_playing(kubix_max7219_private_PONG_GAME)) max7219_show_score(left, right);
}
void kubix_led_pong_goal(unsigned left, unsigned right) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_PONG_GAME)) return;
    kubix_led_pong_score(left, right); kubix_max7219_private_event(MAX7219_EVT_GOAL);
}
void kubix_led_snake_start(unsigned length, unsigned apples) {
    kubix_max7219_private_start(kubix_max7219_private_SNAKE_GAME); max7219_snake(length, apples);
}
void kubix_led_snake_update(unsigned length, unsigned apples) {
    if (kubix_max7219_private_playing(kubix_max7219_private_SNAKE_GAME)) max7219_snake(length, apples);
}
void kubix_led_snake_apple(unsigned length, unsigned apples) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_SNAKE_GAME)) return;
    kubix_led_snake_update(length, apples); kubix_max7219_private_event(MAX7219_EVT_APPLE);
}
void kubix_led_space_start(unsigned lives, unsigned level) {
    kubix_max7219_private_start(kubix_max7219_private_SPACE_GAME); max7219_galaga(lives, level);
}
void kubix_led_space_update(unsigned lives, unsigned level) {
    if (kubix_max7219_private_playing(kubix_max7219_private_SPACE_GAME)) max7219_galaga(lives, level);
}
void kubix_led_space_enemy(unsigned lives, unsigned level) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_SPACE_GAME)) return;
    kubix_led_space_update(lives, level); kubix_max7219_private_event(MAX7219_EVT_ALIEN);
}
void kubix_led_space_wave(unsigned lives, unsigned level) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_SPACE_GAME)) return;
    kubix_led_space_update(lives, level); kubix_max7219_private_event(MAX7219_EVT_NEW_WAVE);
}
void kubix_led_space_life_lost(unsigned lives, unsigned level) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_SPACE_GAME)) return;
    kubix_led_space_update(lives, level);
    if (!lives) kubix_max7219_private_finish(MAX7219_EVT_GALAGA_LOSE); else kubix_max7219_private_event(MAX7219_EVT_MISS);
}
void kubix_led_breakout_start(unsigned lives, unsigned level) {
    kubix_max7219_private_start(kubix_max7219_private_BREAKOUT_GAME); max7219_breakout(lives, level);
}
void kubix_led_breakout_update(unsigned lives, unsigned level) {
    if (kubix_max7219_private_playing(kubix_max7219_private_BREAKOUT_GAME)) max7219_breakout(lives, level);
}
void kubix_led_breakout_level(unsigned lives, unsigned level) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_BREAKOUT_GAME)) return;
    kubix_led_breakout_update(lives, level); kubix_max7219_private_event(MAX7219_EVT_LEVEL);
}
void kubix_led_breakout_life_lost(unsigned lives, unsigned level) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_BREAKOUT_GAME)) return;
    kubix_led_breakout_update(lives, level);
    if (!lives) kubix_max7219_private_finish_text("GAMEOVER"); else kubix_max7219_private_event(MAX7219_EVT_MISS);
}
void kubix_led_tetris_start(uint32_t score) {
    kubix_max7219_private_start(kubix_max7219_private_TETRIS_GAME); max7219_show_number(score);
}
void kubix_led_tetris_score(uint32_t score) {
    if (kubix_max7219_private_playing(kubix_max7219_private_TETRIS_GAME)) max7219_show_number(score);
}
void kubix_led_tetris_lines(uint32_t score) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_TETRIS_GAME)) return;
    kubix_led_tetris_score(score); kubix_max7219_private_event(MAX7219_EVT_LINE);
}
void kubix_led_tetris_level(uint32_t score) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_TETRIS_GAME)) return;
    kubix_led_tetris_score(score); kubix_max7219_private_event(MAX7219_EVT_LEVEL);
}
void kubix_led_road_start(unsigned seconds, unsigned speed, unsigned fuel_pct) {
    kubix_max7219_private_start(kubix_max7219_private_ROAD_GAME);
    kubix_max7219_private_road_seconds=seconds; kubix_max7219_private_road_speed=speed; kubix_max7219_private_road_fuel=fuel_pct;
    kubix_max7219_private_road_refresh=kubix_max7219_private_now_ms();
    max7219_road_update(seconds, speed, fuel_pct, kubix_max7219_private_road_refresh);
}
void kubix_led_road_update(unsigned seconds, unsigned speed, unsigned fuel_pct) {
    if (!kubix_max7219_private_playing(kubix_max7219_private_ROAD_GAME)) return;
    if (seconds != kubix_max7219_private_road_seconds || speed != kubix_max7219_private_road_speed || fuel_pct != kubix_max7219_private_road_fuel) {
        kubix_max7219_private_road_seconds=seconds; kubix_max7219_private_road_speed=speed; kubix_max7219_private_road_fuel=fuel_pct; kubix_max7219_private_road_dirty=1;
    }
}
void kubix_led_road_crash(void) { if (kubix_max7219_private_playing(kubix_max7219_private_ROAD_GAME)) kubix_max7219_private_event(MAX7219_EVT_CRASH); }
void kubix_led_road_crash_end(void) { if (kubix_max7219_private_playing(kubix_max7219_private_ROAD_GAME)) kubix_max7219_private_finish(MAX7219_EVT_CRASH); }
void kubix_led_road_finish(void) { if (kubix_max7219_private_playing(kubix_max7219_private_ROAD_GAME)) kubix_max7219_private_finish(MAX7219_EVT_FINISH); }
void kubix_led_road_timeout(void) { if (kubix_max7219_private_playing(kubix_max7219_private_ROAD_GAME)) kubix_max7219_private_finish(MAX7219_EVT_TIMEOUT); }
void kubix_led_road_no_fuel(void) { if (kubix_max7219_private_playing(kubix_max7219_private_ROAD_GAME)) kubix_max7219_private_finish(MAX7219_EVT_FUEL); }

void kubix_led_win(void) { kubix_max7219_private_finish(MAX7219_EVT_WIN); }
void kubix_led_game_over(void) {
    if (kubix_max7219_private_playing(kubix_max7219_private_SNAKE_GAME)) kubix_max7219_private_finish(MAX7219_EVT_SNAKE_LOSE);
    else if (kubix_max7219_private_playing(kubix_max7219_private_SPACE_GAME)) kubix_max7219_private_finish(MAX7219_EVT_GALAGA_LOSE);
    else kubix_max7219_private_finish_text("GAMEOVER");
}
void kubix_led_record(void) { kubix_max7219_private_event(MAX7219_EVT_RECORD); }
void kubix_led_hit(void) { kubix_max7219_private_event(MAX7219_EVT_HIT); }
void kubix_led_miss(void) { kubix_max7219_private_event(MAX7219_EVT_MISS); }

void kubix_led_tetris_intro(void) {
    if (kubix_max7219_private_playing(kubix_max7219_private_TETRIS_GAME))
        kubix_max7219_private_event(MAX7219_EVT_TETRIS);
}

#undef kubix_max7219_private_READ
#undef kubix_max7219_private_WRITE
#endif /* implementation */
