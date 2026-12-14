#pragma once
#include "../assets.h"
#include "../include/hub75.h"
#include "../include/kubix_botones.h"
#include "../include/text.h"
#include "../roadf_assets.h"

void roadF_init(GameMode mode);
int roadF_input(int key);
int roadF_tick(void);
void roadF_render(void);
void roadF_mode_menu(void);
void roadF_pause(void);
void roadF_over(void);
