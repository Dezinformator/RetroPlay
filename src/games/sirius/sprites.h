#pragma once
#include "display.h"
#include "enemies_sprites.h"
#include "player_sprites.h"
#include "bonus_sprites.h"

inline void drawSpriteToFB(const uint8_t* spr, uint8_t w, uint8_t h,
                            int16_t x, int16_t y, const uint16_t* pal) {
    for (uint8_t r=0; r<h; r++)
        for (uint8_t c=0; c<w; c++) {
            uint8_t idx = pgm_read_byte(spr + r*w + c);
            if (idx) fb.drawPixel(x+c, y+r, pal[idx]);
        }
}
inline void drawSpriteToFBWhite(const uint8_t* spr, uint8_t w, uint8_t h,
                                  int16_t x, int16_t y) {
    for (uint8_t r=0; r<h; r++)
        for (uint8_t c=0; c<w; c++)
            if (pgm_read_byte(spr + r*w + c)) fb.drawPixel(x+c, y+r, 0xFFFF);
}

void spr_player(int px, int py, int fc);
void spr_enemy(uint8_t type, int px, int py, int fc, bool flash);
void spr_powerup(uint8_t type, int px, int py);
void spr_explosion(float x, float y, uint8_t frame, uint8_t size);
void spr_player_bullet(int px, int py, bool toggle);
void spr_crossed(int px, int py, uint8_t frame);
void spr_enemy_bullet(int px, int py);
void spr_laser(int playerX, int playerY, uint8_t animFrame);
void spr_life_icon(int px, int py);
void spr_star(int px, int py, uint16_t color);
