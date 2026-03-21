#include "sprites.h"
#include "config.h"

// ============================================================
//  sprites.cpp — отрисовка спрайтов
//
//  Анимация выхлопа:
//    Рисуем затемняющий крестообразный ореол (полупрозрачный
//    чёрный, 5-9 пикселей) ПОВЕРХ спрайта над соплами.
//    Это даёт эффект пульсирующего "провала" — как будто
//    в этом месте что-то горит/светится внутрь.
//    Ореол мигает: чётные кадры = тёмнее, нечётные = чуть светлее.
//
//  Корабль игрока:
//    PLAYER_Y = GAME_BOT - PLAYER_H - 2
//    Гарантирует что весь спрайт (48x56) видим.
// ============================================================

// ============================================================
//  Затемнение выхлопа
//  cx, cy — центр сопла на экране
//  radius  — радиус ореола (2-4)
//  dark    — цвет затемнения (обычно 0x0000 или 0x0841)
// ============================================================
static inline void drawExhaustDim(int16_t cx, int16_t cy,
                                   uint8_t radius, uint16_t dark) {
    fb.drawPixel(cx,   cy,   dark);
    fb.drawPixel(cx-1, cy,   dark);
    fb.drawPixel(cx+1, cy,   dark);
    fb.drawPixel(cx,   cy-1, dark);
    fb.drawPixel(cx,   cy+1, dark);
    if (radius >= 2) {
        fb.drawPixel(cx-1, cy-1, dark);
        fb.drawPixel(cx+1, cy-1, dark);
        fb.drawPixel(cx-1, cy+1, dark);
        fb.drawPixel(cx+1, cy+1, dark);
    }
    if (radius >= 3) {
        fb.drawPixel(cx-2, cy,   dark);
        fb.drawPixel(cx+2, cy,   dark);
        fb.drawPixel(cx,   cy-2, dark);
        fb.drawPixel(cx,   cy+2, dark);
        fb.drawPixel(cx-2, cy-1, dark);
        fb.drawPixel(cx+2, cy-1, dark);
        fb.drawPixel(cx-1, cy-2, dark);
        fb.drawPixel(cx+1, cy-2, dark);
    }
}

// ============================================================
//  ИГРОК (48x56)
//  Сопла: col~17 и col~29, row~50 (нижняя часть спрайта)
//  PLAYER_Y обеспечивает что нижняя часть не обрезана:
//    py = GAME_BOT - PLAYER_H - 2  →  py + 56 = GAME_BOT - 2
// ============================================================
void spr_player(int px, int py, bool flash, int frameCount) {
    if (flash && (frameCount / 5) % 2 == 0) return;

    drawSpriteToFB(SPRITE_PLAYER, SPRITE_PLAYER_W, SPRITE_PLAYER_H,
                   px, py, PAL_PLAYER);

    // Затемняющий ореол над соплами — пульсирует раз в 8 кадров
    // Тёмный на чётных фреймах группы, чуть светлее на нечётных
    bool pulse = ((frameCount / 4) % 2 == 0);
    uint16_t dim = pulse ? 0x0000 : 0x0841;  // чёрный / очень тёмный

    drawExhaustDim(px + 17, py + 51, 3, dim);
    drawExhaustDim(px + 29, py + 51, 3, dim);
}

// ============================================================
//  HEAVY (boss спрайт = тяжёлый враг) (42x56)
//  Сопла: col~18 и col~23, верхняя часть (row~1-2)
// ============================================================
void spr_boss(int px, int py, int frame) {
    drawSpriteToFB(SPRITE_BOSS, SPRITE_BOSS_W, SPRITE_BOSS_H,
                   px, py, PAL_BOSS);
    bool pulse = ((frame / 4) % 2 == 0);
    uint16_t dim = pulse ? 0x0000 : 0x0841;
    drawExhaustDim(px + 18, py + 1, 2, dim);
    drawExhaustDim(px + 23, py + 1, 2, dim);
}

// ============================================================
//  CRASHER (butterfly спрайт) (48x62)
//  Сопла боковые: col~3, col~44, row~49
// ============================================================
void spr_butterfly(int px, int py, int frame) {
    drawSpriteToFB(SPRITE_BUTTERFLY, SPRITE_BUTTERFLY_W, SPRITE_BUTTERFLY_H,
                   px, py, PAL_BUTTERFLY);
    bool pulse = ((frame / 4) % 2 == 0);
    uint16_t dim = pulse ? 0x0000 : 0x0841;
    drawExhaustDim(px + 3,  py + 49, 2, dim);
    drawExhaustDim(px + 44, py + 49, 2, dim);
}

// ============================================================
//  STINGER (bee спрайт) (35x49)
//  Сопла: col~11 и col~22, row~40
// ============================================================
void spr_bee(int px, int py, int frame) {
    drawSpriteToFB(SPRITE_BEE, SPRITE_BEE_W, SPRITE_BEE_H,
                   px, py, PAL_BEE);
    bool pulse = ((frame / 4) % 2 == 0);
    uint16_t dim = pulse ? 0x0000 : 0x0841;
    drawExhaustDim(px + 11, py + 40, 2, dim);
    drawExhaustDim(px + 22, py + 40, 2, dim);
}

// ============================================================
//  ПУЛЯ ИГРОКА (2x8)
//  Белый сердечник + светло-синий ореол
// ============================================================
void spr_player_bullet(int px, int py) {
    fb.drawFastVLine(px,     py, 8, PAL_PLAYER[6]);
    fb.drawFastVLine(px + 1, py, 8, PAL_PLAYER[6]);
    fb.drawPixel(px,     py, PAL_PLAYER[8]);
    fb.drawPixel(px + 1, py, PAL_PLAYER[8]);
}

// ============================================================
//  ПУЛЯ ВРАГА (2x6)
//  Красная + тёмно-красный хвост
// ============================================================
void spr_enemy_bullet(int px, int py) {
    fb.drawFastVLine(px,     py, 6, PAL_BEE[4]);
    fb.drawFastVLine(px + 1, py, 6, PAL_BEE[4]);
    fb.drawPixel(px,     py + 5, PAL_BEE[6]);
    fb.drawPixel(px + 1, py + 5, PAL_BEE[6]);
}

// ============================================================
//  ВЗРЫВ (5 кадров — для процедурного взрыва без спрайта)
// ============================================================
void spr_explosion(int cx, int cy, int frame) {
    if (frame >= 5) return;
    static const uint8_t  radii[] = { 3, 6, 9, 7, 4 };
    static const uint16_t outer[] = { 0xFF0C, 0xFD04, 0xFAA0, 0xDA65, 0x60E2 };
    static const uint16_t inner[] = { 0xFFFF, 0xFF0C, 0xFD04, 0xFAA0, 0xA183 };
    fb.fillCircle(cx, cy, radii[frame], outer[frame]);
    if (radii[frame] > 2)
        fb.fillCircle(cx, cy, radii[frame] - 2, inner[frame]);
}

// ============================================================
//  ИКОНКА ЖИЗНИ (8x6)
// ============================================================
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

// ============================================================
//  ЗВЕЗДА ФОНА
// ============================================================
void spr_star(int px, int py, uint16_t color) {
    fb.drawPixel(px, py, color);
}
