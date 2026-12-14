#pragma once
#include "../include/hub75.h"
#include "../include/text.h"
#include "../snake_assets.h"

void snake_init(GameMode mode);
int snake_input(int key);
int snake_tick(void);
void snake_render(void);
void snake_mode_menu(void);
void snake_pause(void);
void snake_over(void);
/* 2 jugadores: estado de los dos mandos, en cada tick (ver snake.c) */
void snake_set_controller_state(uint8_t p1, uint8_t p2);
/* Puntajes: el de la partida de 1 PLAYER y el record guardado (para "HI"). */
uint32_t snake_get_score(void);
void snake_set_best(uint32_t best);
