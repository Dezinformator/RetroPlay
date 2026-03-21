#pragma once
#include "display.h"
#include "sprites_data.h"
#include "boss_sprites.h"

// ============================================================
//  sprites.h — объявления функций отрисовки
//
//  drawSpriteToFB() — определена inline в sprites_data.h
//
//  Соответствие спрайт-файла → враг в игре:
//    SPRITE_BEE       → ETYPE_STINGER  (spr_bee)
//    SPRITE_BOSS      → ETYPE_HEAVY    (spr_boss / spr_heavy)
//    SPRITE_BUTTERFLY → ETYPE_CRASHER  (spr_butterfly)
//    SPRITE_PLAYER    → игрок          (spr_player)
// ============================================================

// ============================================================
//  drawSpriteToFBWhite — рендер спрайта целиком белым цветом
//  Используется для hit-flash (вспышка при попадании).
//  Рисует силуэт модели, не прямоугольник.
// ============================================================
inline void drawSpriteToFBWhite(const uint8_t* sprite,
                                 uint8_t w, uint8_t h,
                                 int16_t x, int16_t y) {
    for (uint8_t row = 0; row < h; row++) {
        for (uint8_t col = 0; col < w; col++) {
            uint8_t idx = pgm_read_byte(sprite + row * w + col);
            if (idx == 0) continue;
            fb.drawPixel(x + col, y + row, 0xFFFF);
        }
    }
}

// Враги рядовые
void spr_player   (int px, int py, bool flash, int frameCount);
void spr_bee      (int px, int py, int frame);   // STINGER
void spr_boss     (int px, int py, int frame);   // HEAVY
void spr_butterfly(int px, int py, int frame);   // CRASHER

// Снаряды
void spr_player_bullet(int px, int py);
void spr_enemy_bullet (int px, int py);

// Взрыв процедурный (5 кадров, без спрайта)
void spr_explosion(int cx, int cy, int frame);

// HUD
void spr_life_icon(int px, int py);
void spr_star     (int px, int py, uint16_t color);