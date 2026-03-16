#include "sprites.h"
#include "config.h"

// ============================================================
//  sprites.cpp — отрисовка спрайтов в фреймбуфер fb
//  Враги используют PAL_ENEMY, игрок — PAL_PLAYER
// ============================================================

// ===== БАЗОВАЯ ОТРИСОВКА С ПАЛИТРОЙ =====
void drawSpriteToFB(const uint8_t* sprite, uint8_t w, uint8_t h,
                    int16_t x, int16_t y, const uint16_t* palette) {
    for (uint8_t row = 0; row < h; row++) {
        for (uint8_t col = 0; col < w; col++) {
            uint8_t idx = pgm_read_byte(sprite + row * w + col);
            if (idx == 0) continue;
            fb.drawPixel(x + col, y + row, palette[idx]);
        }
    }
}

// ===== АНИМИРОВАННАЯ ОТРИСОВКА =====
// frame=1 — индексы 4,5,6 сдвигаются на шаг вверх (пульсация свечения)
void drawSpriteToFB_anim(const uint8_t* sprite, uint8_t w, uint8_t h,
                          int16_t x, int16_t y, int frame,
                          const uint16_t* palette) {
    for (uint8_t row = 0; row < h; row++) {
        for (uint8_t col = 0; col < w; col++) {
            uint8_t idx = pgm_read_byte(sprite + row * w + col);
            if (idx == 0) continue;
            if (frame == 1 && idx >= 4 && idx <= 6) idx++;
            if (idx > 12) idx = 12;
            fb.drawPixel(x + col, y + row, palette[idx]);
        }
    }
}

// ===== КОРАБЛЬ ИГРОКА (32x24) =====
void spr_player(int px, int py, bool flash, int frameCount) {
    if (flash && (frameCount / 5) % 2 == 0) return;
    drawSpriteToFB(SPRITE_PLAYER, SPRITE_PLAYER_W, SPRITE_PLAYER_H,
                   px, py, PAL_PLAYER);
}

// ===== ПЧЕЛА (24x20) =====
void spr_bee(int px, int py, int frame) {
    drawSpriteToFB_anim(SPRITE_BEE, SPRITE_BEE_W, SPRITE_BEE_H,
                        px, py, frame, PAL_ENEMY);
}

// ===== БАБОЧКА (28x24) =====
void spr_butterfly(int px, int py, int frame) {
    drawSpriteToFB_anim(SPRITE_BUTTERFLY, SPRITE_BUTTERFLY_W, SPRITE_BUTTERFLY_H,
                        px, py, frame, PAL_ENEMY);
}

// ===== БОСС (36x28) =====
void spr_boss(int px, int py, int frame) {
    drawSpriteToFB_anim(SPRITE_BOSS, SPRITE_BOSS_W, SPRITE_BOSS_H,
                        px, py, frame, PAL_ENEMY);
}

// ===== ПУЛЯ ИГРОКА (2x8) =====
void spr_player_bullet(int px, int py) {
    fb.drawFastVLine(px,     py, 8, PAL_PLAYER[7]);  // светлый металл
    fb.drawFastVLine(px + 1, py, 8, PAL_PLAYER[7]);
    fb.drawPixel(px,     py, PAL_PLAYER[8]);           // белый кончик
    fb.drawPixel(px + 1, py, PAL_PLAYER[8]);
}

// ===== ПУЛЯ ВРАГА (2x6) =====
void spr_enemy_bullet(int px, int py) {
    fb.drawFastVLine(px,     py, 6, PAL_ENEMY[6]);   // оранжевый
    fb.drawFastVLine(px + 1, py, 6, PAL_ENEMY[6]);
    fb.drawPixel(px,     py + 5, PAL_ENEMY[10]);      // красный хвост
    fb.drawPixel(px + 1, py + 5, PAL_ENEMY[10]);
}

// ===== ВЗРЫВ (5 кадров) =====
void spr_explosion(int cx, int cy, int frame) {
    if (frame >= 5) return;
    // Взрыв в цветах PAL_ENEMY — от яркого ядра к тёмному остатку
    static const uint8_t  radii[] = { 3, 6, 9, 7, 4 };
    static const uint16_t outer[] = {
        0xFF0C,  // frame 0: ярко-жёлтый
        0xFD04,  // frame 1: жёлто-оранжевый
        0xFAA0,  // frame 2: оранжево-красный
        0xDA65,  // frame 3: красно-оранжевый
        0x60E2   // frame 4: тёмно-красный
    };
    static const uint16_t inner[] = {
        0xFFFF,  // frame 0: белый центр
        0xFF0C,  // frame 1: ярко-жёлтый
        0xFD04,  // frame 2: жёлто-оранжевый
        0xFAA0,  // frame 3: оранжевый
        0xA183   // frame 4: средний красный
    };
    fb.fillCircle(cx, cy, radii[frame], outer[frame]);
    if (radii[frame] > 2)
        fb.fillCircle(cx, cy, radii[frame] - 2, inner[frame]);
}

// ===== ИКОНКА ЖИЗНИ (8x6) — мини силуэт корабля =====
void spr_life_icon(int px, int py) {
    fb.drawPixel(px + 3, py,     PAL_PLAYER[8]);
    fb.drawPixel(px + 4, py,     PAL_PLAYER[8]);
    fb.drawFastHLine(px + 2, py + 1, 4, PAL_PLAYER[6]);
    fb.drawFastHLine(px + 1, py + 2, 6, PAL_PLAYER[5]);
    fb.drawFastHLine(px,     py + 3, 8, PAL_PLAYER[4]);
    fb.drawFastHLine(px + 1, py + 4, 6, PAL_PLAYER[3]);
    fb.drawPixel(px + 1, py + 5, PAL_PLAYER[10]);
    fb.drawPixel(px + 6, py + 5, PAL_PLAYER[10]);
}

// ===== ЗВЕЗДА ФОНА =====
void spr_star(int px, int py, uint16_t color) {
    fb.drawPixel(px, py, color);
}