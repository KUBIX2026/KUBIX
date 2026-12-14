#pragma once
#include "../include/hub75.h"
#include "../include/text.h"
#include "../snake_assets.h"

void snake_init(GameMode mode);
void snake_set_controller_state(uint8_t nes_buttons, uint8_t ps2_buttons);
int snake_input(int key);
int snake_tick(void);
void snake_render(void);
void snake_mode_menu(void);
void snake_pause(void);
void snake_over(void);
