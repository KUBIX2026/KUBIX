/* sonidos.h: generado por firmware/TOOLS/wav2sonidos.py; no editar a mano.
 *   python3 ../TOOLS/wav2sonidos.py ASSETS/SONIDOS/sonidos.txt -o include/i2s/sonidos
 * Fs = 27000000 / (32 * 53) = 15919.8 Hz, u8 (128 = silencio), 17 sonidos, 70296 bytes en la flash.
 *
 * Uso (despues de sonido_iniciar()):
 *   SONAR(comer);   // = sonido_reproducir(SONIDO_comer, SONIDO_comer_n)
 */
#ifndef SONIDOS_H
#define SONIDOS_H

#include <stdint.h>

#define SONIDOS_FS_HZ 15920u   /* 15919.8 Hz */

extern const uint8_t  SONIDO_beep[];   /*  150.0 ms  tonos/beep.wav */
extern const uint32_t SONIDO_beep_n;
extern const uint8_t  SONIDO_menu_mover[];   /*   25.1 ms  tonos/menu_mover.wav */
extern const uint32_t SONIDO_menu_mover_n;
extern const uint8_t  SONIDO_menu_ok[];   /*   80.2 ms  tonos/menu_ok.wav */
extern const uint32_t SONIDO_menu_ok_n;
extern const uint8_t  SONIDO_menu_atras[];   /*   80.2 ms  tonos/menu_atras.wav */
extern const uint32_t SONIDO_menu_atras_n;
extern const uint8_t  SONIDO_pausa[];   /*  130.2 ms  tonos/pausa.wav */
extern const uint32_t SONIDO_pausa_n;
extern const uint8_t  SONIDO_inicio[];   /*  633.4 ms  Intro_1_8bit_mono.wav */
extern const uint32_t SONIDO_inicio_n;
extern const uint8_t  SONIDO_game_over[];   /*  825.1 ms  Choque_3_8bit_mono.wav */
extern const uint32_t SONIDO_game_over_n;
extern const uint8_t  SONIDO_snake_muere[];   /*  745.7 ms  snake_8bit_mono.wav */
extern const uint32_t SONIDO_snake_muere_n;
extern const uint8_t  SONIDO_space_muere[];   /*  550.0 ms  space_8bit_mono.wav */
extern const uint32_t SONIDO_space_muere_n;
extern const uint8_t  SONIDO_comer[];   /*   70.1 ms  tonos/comer.wav */
extern const uint32_t SONIDO_comer_n;
extern const uint8_t  SONIDO_rebote[];   /*  160.1 ms  PONG_8bit_mono.wav */
extern const uint32_t SONIDO_rebote_n;
extern const uint8_t  SONIDO_punto[];   /*  140.2 ms  tonos/punto.wav */
extern const uint32_t SONIDO_punto_n;
extern const uint8_t  SONIDO_tetris_rotar[];   /*   15.1 ms  tonos/tetris_rotar.wav */
extern const uint32_t SONIDO_tetris_rotar_n;
extern const uint8_t  SONIDO_tetris_fijar[];   /*  120.1 ms  HeavySoftLanding1_8bit_mono.wav */
extern const uint32_t SONIDO_tetris_fijar_n;
extern const uint8_t  SONIDO_tetris_linea[];   /*  150.0 ms  tonos/tetris_linea.wav */
extern const uint32_t SONIDO_tetris_linea_n;
extern const uint8_t  SONIDO_tetris_cuatro[];   /*  360.1 ms  tonos/tetris_cuatro.wav */
extern const uint32_t SONIDO_tetris_cuatro_n;
extern const uint8_t  SONIDO_explosion[];   /*  180.2 ms  tonos/explosion.wav */
extern const uint32_t SONIDO_explosion_n;

#define SONAR(nombre) sonido_reproducir(SONIDO_##nombre, SONIDO_##nombre##_n)

#endif
