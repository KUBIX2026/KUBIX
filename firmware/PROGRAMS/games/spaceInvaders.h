#pragma once
#include "../include/hub75.h"
#include "../include/text.h"
#include "../si_assets.h"

/* Botones del control NES (peripheral_nes en 0x00490000, registro 0x10). */
#ifndef IO_BUTTONS
#define IO_BUTTONS 0x00490010u
#endif

void si_init(GameMode mode);
int si_input(int key);
int si_tick(void);
void si_render(void);
void si_mode_menu(void);
void si_pause(void);
void si_over(void);
