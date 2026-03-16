#pragma once
#include "display.h"
#include "sprites_data.h"

// ============================================================
//  sprites.h — рисование спрайтов в фреймбуфер fb
//  Враги: PAL_ENEMY, Игрок: PAL_PLAYER
// ============================================================

void drawSpriteToFB(const uint8_t* sprite, uint8_t w, uint8_t h,
                    int16_t x, int16_t y, const uint16_t* palette);

void drawSpriteToFB_anim(const uint8_t* sprite, uint8_t w, uint8_t h,
                          int16_t x, int16_t y, int frame,
                          const uint16_t* palette);

void spr_player(int px, int py, bool flash, int frameCount);
void spr_bee(int px, int py, int frame);
void spr_butterfly(int px, int py, int frame);
void spr_boss(int px, int py, int frame);
void spr_player_bullet(int px, int py);
void spr_enemy_bullet(int px, int py);
void spr_explosion(int cx, int cy, int frame);
void spr_life_icon(int px, int py);
void spr_star(int px, int py, uint16_t color);