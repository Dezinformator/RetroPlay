#pragma once
#include <Arduino.h>

void level1_init();
void level1_update(int frameCount);
void level1_check_player_bullets();
void level1_check_laser(float lx, float ly, uint8_t lw, uint8_t lh);
void level1_draw_boss();