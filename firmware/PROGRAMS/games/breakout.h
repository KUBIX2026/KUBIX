#pragma once
#include "../breakout_assets.h"
#include "../include/hub75.h"
#include "../include/kubix_botones.h"
#include "../include/text.h"

void breakout_init(GameMode mode);
int breakout_input(int key);
int breakout_tick(void);
void breakout_render(void);
void breakout_mode_menu(void);
void breakout_pause(void);
void breakout_over(void);
