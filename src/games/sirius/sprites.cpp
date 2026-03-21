#include "sprites.h"
#include "config.h"

// ============================================================
//  sprites.cpp — отрисовка спрайтов в фреймбуфер fb
//
//  Анимация выхлопа: ореол чуть светлее вокруг сопел,
//  рисуется ПОВЕРХ спрайта через drawExhaustGlow().
//  Никаких сдвигов индексов — весь спрайт стабилен.
// ============================================================

// ===== ОРЕОЛ ВЫХЛОПА =====
// Рисует светлый полупрозрачный круг вокруг центра сопла.
// glowColor — светлый цвет (на 1-2 шага ярче самого выхлопа).
// radius — радиус ореола в пикселях (обычно 2-4).
// Используем fillCircle с чуть осветлённым цветом.
static inline void drawExhaustGlow(int16_t cx, int16_t cy,
                                    uint8_t radius, uint16_t glowColor) {
    // Рисуем крестообразный мягкий ореол (без fillCircle чтобы не перебить спрайт)
    // Центр + соседние пиксели = мягкое свечение
    fb.drawPixel(cx,   cy,   glowColor);
    fb.drawPixel(cx-1, cy,   glowColor);
    fb.drawPixel(cx+1, cy,   glowColor);
    fb.drawPixel(cx,   cy-1, glowColor);
    fb.drawPixel(cx,   cy+1, glowColor);
    if (radius >= 2) {
        fb.drawPixel(cx-1, cy-1, glowColor);
        fb.drawPixel(cx+1, cy-1, glowColor);
        fb.drawPixel(cx-1, cy+1, glowColor);
        fb.drawPixel(cx+1, cy+1, glowColor);
    }
    if (radius >= 3) {
        fb.drawPixel(cx-2, cy,   glowColor);
        fb.drawPixel(cx+2, cy,   glowColor);
        fb.drawPixel(cx,   cy-2, glowColor);
        fb.drawPixel(cx,   cy+2, glowColor);
    }
}

// ===== КОРАБЛЬ ИГРОКА (48x56) =====
// Сопла: два выхлопа col~17 и col~29, row~50-52
void spr_player(int px, int py, bool flash, int frameCount) {
    if (flash && (frameCount / 5) % 2 == 0) return;
    drawSpriteToFB(SPRITE_PLAYER, SPRITE_PLAYER_W, SPRITE_PLAYER_H,
                   px, py, PAL_PLAYER);
    // Ореол сопел — чуть светлее выхлопа (#f4d7b2 -> 0xFFFF осветлён)
    uint16_t glow = 0xF6F6;  // светло-кремовый ореол
    drawExhaustGlow(px + 17, py + 51, 2, glow);
    drawExhaustGlow(px + 29, py + 51, 2, glow);
}

// ===== БОСС (42x56) =====
// Сопла: два выхлопа col~18 и col~23, row~0-2 (нос сверху)
void spr_boss(int px, int py, int frame) {
    drawSpriteToFB(SPRITE_BOSS, SPRITE_BOSS_W, SPRITE_BOSS_H,
                   px, py, PAL_BOSS);
    // Ореол сопел сверху (босс летит носом вниз — выхлоп вверху)
    uint16_t glow = 0xEEF4;  // светло-золотистый
    drawExhaustGlow(px + 18, py + 1, 2, glow);
    drawExhaustGlow(px + 23, py + 1, 2, glow);
}

// ===== БАБОЧКА (48x62) =====
// Сопла: два блока col~3 и col~44, row~48-51
void spr_butterfly(int px, int py, int frame) {
    drawSpriteToFB(SPRITE_BUTTERFLY, SPRITE_BUTTERFLY_W, SPRITE_BUTTERFLY_H,
                   px, py, PAL_BUTTERFLY);
    // Ореол боковых сопел
    uint16_t glow = 0x9F3E;  // светло-голубой (в тоне бабочки)
    drawExhaustGlow(px + 3,  py + 49, 2, glow);
    drawExhaustGlow(px + 44, py + 49, 2, glow);
}

// ===== ПЧЕЛА (35x49) =====
// Сопла: два блока col~11 и col~22, row~37-42
void spr_bee(int px, int py, int frame) {
    drawSpriteToFB(SPRITE_BEE, SPRITE_BEE_W, SPRITE_BEE_H,
                   px, py, PAL_BEE);
    // Ореол сопел
    uint16_t glow = 0xCA85;  // оранжево-красный светлее
    drawExhaustGlow(px + 11, py + 40, 2, glow);
    drawExhaustGlow(px + 22, py + 40, 2, glow);
}

// ===== ПУЛЯ ИГРОКА (2x8) =====
void spr_player_bullet(int px, int py) {
    fb.drawFastVLine(px,     py, 8, PAL_PLAYER[8]);
    fb.drawFastVLine(px + 1, py, 8, PAL_PLAYER[8]);
    fb.drawPixel(px,     py, PAL_PLAYER[6]);
    fb.drawPixel(px + 1, py, PAL_PLAYER[6]);
}

// ===== ПУЛЯ ВРАГА (2x6) =====
void spr_enemy_bullet(int px, int py) {
    fb.drawFastVLine(px,     py, 6, PAL_BEE[4]);
    fb.drawFastVLine(px + 1, py, 6, PAL_BEE[4]);
    fb.drawPixel(px,     py + 5, PAL_BEE[6]);
    fb.drawPixel(px + 1, py + 5, PAL_BEE[6]);
}

// ===== ВЗРЫВ (5 кадров) =====
void spr_explosion(int cx, int cy, int frame) {
    if (frame >= 5) return;
    static const uint8_t  radii[] = { 3, 6, 9, 7, 4 };
    static const uint16_t outer[] = {
        0xFF0C, 0xFD04, 0xFAA0, 0xDA65, 0x60E2
    };
    static const uint16_t inner[] = {
        0xFFFF, 0xFF0C, 0xFD04, 0xFAA0, 0xA183
    };
    fb.fillCircle(cx, cy, radii[frame], outer[frame]);
    if (radii[frame] > 2)
        fb.fillCircle(cx, cy, radii[frame] - 2, inner[frame]);
}

// ===== ИКОНКА ЖИЗНИ (8x6) =====
void spr_life_icon(int px, int py) {
    fb.drawPixel(px + 3, py,     PAL_PLAYER[6]);
    fb.drawPixel(px + 4, py,     PAL_PLAYER[6]);
    fb.drawFastHLine(px + 2, py + 1, 4, PAL_PLAYER[5]);
    fb.drawFastHLine(px + 1, py + 2, 6, PAL_PLAYER[4]);
    fb.drawFastHLine(px,     py + 3, 8, PAL_PLAYER[4]);
    fb.drawFastHLine(px + 1, py + 4, 6, PAL_PLAYER[3]);
    fb.drawPixel(px + 1, py + 5, PAL_PLAYER[9]);
    fb.drawPixel(px + 6, py + 5, PAL_PLAYER[9]);
}

// ===== ЗВЕЗДА ФОНА =====
void spr_star(int px, int py, uint16_t color) {
    fb.drawPixel(px, py, color);
}