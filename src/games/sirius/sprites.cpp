#include "sprites.h"
#include "sirius_config.h"  // константы игры (ETYPE_COUNT, ENEMY_W, PU_COUNT и т.д.)
#include "config.h"

static void drawExhaust(int16_t cx, int16_t cy, bool p) {
    uint16_t c = p ? 0xFC00 : 0xFD20;
    fb.drawPixel(cx-1,cy,c); fb.drawPixel(cx,cy,c); fb.drawPixel(cx+1,cy,c);
    fb.drawPixel(cx, cy+1, p ? 0xFF00:0xFCA0);
}

void spr_player(int px, int py, int fc) {
    drawSpriteToFB(SPR_PLAYER,SPR_PLAYER_W,SPR_PLAYER_H,px,py,PAL_PLAYER);
    bool p=(fc/4)%2;
    drawExhaust(px+SPR_PLAYER_W/2-4, py+SPR_PLAYER_H-2, p);
    drawExhaust(px+SPR_PLAYER_W/2+3, py+SPR_PLAYER_H-2, p);
}

static const uint8_t*  const ESPR[]={ SPR_A_STINGER, SPR_STRIDER, SPR_OCTOPUS };
static const uint16_t* const EPAL[]={ PAL_A_STINGER, PAL_STRIDER, PAL_OCTOPUS };

void spr_enemy(uint8_t t, int px, int py, int fc, bool flash) {
    if (t>=ETYPE_COUNT) return;
    uint8_t w=ENEMY_W(t), h=ENEMY_H(t);
    if (flash) drawSpriteToFBWhite(ESPR[t],w,h,px,py);
    else       drawSpriteToFB(ESPR[t],w,h,px,py,EPAL[t]);
}

// Таблицы бонусов
static const uint8_t* const PUSPR[PU_COUNT]={
    SPR_3WAY, SPR_BOMB, SPR_BONUS_POINTS, SPR_COIN,
    SPR_EXTRA_LIFE, SPR_LASER, SPR_RAPID, SPR_SHIELD, SPR_SPEEDUP, SPR_CROSSED
};
static const uint16_t* const PUPAL[PU_COUNT]={
    PAL_3WAY, PAL_BOMB, PAL_BONUS_POINTS, PAL_COIN,
    PAL_EXTRA_LIFE, PAL_LASER, PAL_RAPID, PAL_SHIELD, PAL_SPEEDUP, PAL_CROSSED
};

void spr_powerup(uint8_t t, int px, int py) {
    if (t>=PU_COUNT || !PUSPR[t] || !PUPAL[t]) return;
    drawSpriteToFB(PUSPR[t],PU_W(t),PU_H(t),px,py,PUPAL[t]);
}

// Взрывы — геометрия
void spr_explosion(float ex, float ey, uint8_t frame, uint8_t size) {
    if (frame>=6) return;
    int x=(int)ex, y=(int)ey;
    static const uint8_t radii[3][6]={{3,5,6,5,3,1},{5,8,10,9,6,2},{8,12,16,14,10,3}};
    static const uint16_t colors[6]={0xFFFF,0xFFE0,0xFD20,0xFD00,0xF800,0x8000};
    uint8_t sz=size<3?size:2;
    uint8_t r=radii[sz][frame];
    if (r>1) fb.fillCircle(x,y,r,colors[frame]);
    if (r>3) fb.fillCircle(x,y,r/2,0xFFFF);
}

// Пуля игрока: чередуем shotG и shotB
void spr_player_bullet(int px, int py, bool toggle) {
    if (toggle) {
        drawSpriteToFB(SPR_SHOTB,SPR_SHOTB_W,SPR_SHOTB_H,px,py,PAL_SHOTB);
    } else {
        drawSpriteToFB(SPR_SHOTG,SPR_SHOTG_W,SPR_SHOTG_H,px,py,PAL_SHOTG);
    }
}

// Crossed — 6-кадровая анимация, два переплетённых шара
static const uint8_t* const CRSPR[6]={
    SPR_CROSSED1,SPR_CROSSED2,SPR_CROSSED3,SPR_CROSSED4,SPR_CROSSED5,SPR_CROSSED6
};
static const uint16_t* const CRPAL[6]={
    PAL_CROSSED1,PAL_CROSSED2,PAL_CROSSED3,PAL_CROSSED4,PAL_CROSSED5,PAL_CROSSED6
};

void spr_crossed(int px, int py, uint8_t frame) {
    uint8_t f=frame%6;
    drawSpriteToFB(CRSPR[f],SPR_CROSSED1_W,SPR_CROSSED1_H,px,py,CRPAL[f]);
}

// Пуля врага
void spr_enemy_bullet(int px, int py) {
    fb.fillRect(px,py,2,6,0xFD20);
    fb.drawPixel(px,py,0xFFFF); fb.drawPixel(px+1,py,0xFFFF);
}

// Таблица кадров лазера (30x232 каждый)
static const uint8_t*  const LASER_SPR[5]={ SPR_LASER_F1, SPR_LASER_F2, SPR_LASER_F3, SPR_LASER_F4, SPR_LASER_F5 };
static const uint16_t* const LASER_PAL[5]={ PAL_LASER_F1, PAL_LASER_F2, PAL_LASER_F3, PAL_LASER_F4, PAL_LASER_F5 };

// Лазер — рисуем кадр 30x232 целиком, центрируем по игроку
// Спрайт уже содержит свечение, искры, всю анимацию
void spr_laser(int playerX, int playerY, uint8_t animFrame) {
    uint8_t f = animFrame % 5;
    // Центрируем по x: середина корабля минус половина ширины спрайта
    int16_t lx = (int16_t)(playerX + PLAYER_W/2 - SPR_LASER_F1_W/2);
    // Y: спрайт идёт от GAME_TOP вниз
    int16_t ly = GAME_TOP;
    drawSpriteToFB(LASER_SPR[f], SPR_LASER_F1_W, SPR_LASER_F1_H, lx, ly, LASER_PAL[f]);
}

void spr_life_icon(int px, int py) {
    fb.drawPixel(px+3,py,0x07FF); fb.drawPixel(px+4,py,0x07FF);
    fb.drawFastHLine(px+2,py+1,4,0xBDF7);
    fb.drawFastHLine(px+1,py+2,6,0xBDF7);
    fb.drawFastHLine(px,  py+3,8,0x8C51);
    fb.drawFastHLine(px+1,py+4,6,0x8C51);
}

void spr_star(int px, int py, uint16_t c) { fb.drawPixel(px,py,c); }