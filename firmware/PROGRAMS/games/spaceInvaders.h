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
