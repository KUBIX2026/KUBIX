#pragma once
#include "../include/hub75.h"
#include "../include/text.h"
#include "../si_assets.h"

void si_init(GameMode mode);
int si_input(int key);
int si_tick(void);
void si_render(void);
void si_mode_menu(void);
void si_pause(void);
void si_over(void);
/* 2 jugadores: estado de los dos mandos, en cada tick (ver spaceInvaders.c) */
void si_set_controller_state(uint8_t p1, uint8_t p2);
/* Puntaje del equipo, para la tabla de records */
uint32_t si_get_score(void);
