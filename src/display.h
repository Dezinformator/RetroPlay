#pragma once
#include <TFT_eSPI.h>

// ============================================================
//  display.h — графический движок
// ============================================================

// Глобальные объекты — объявления (extern)
extern TFT_eSPI   tft;
extern TFT_eSprite fb;

// Цветовая палитра (RGB565)
#define COL_BLACK     0x0000
#define COL_WHITE     0xFFFF
#define COL_CYAN      0x07FF
#define COL_YELLOW    0xFFE0
#define COL_RED       0xF800
#define COL_GREEN     0x07E0
#define COL_BLUE      0x001F
#define COL_ORANGE    0xFD20
#define COL_PURPLE    0x780F
#define COL_LTGRAY    0xC618
#define COL_DKGRAY    0x4208
#define COL_NAVY      0x000F
#define COL_DARKBLUE  0x18CE
#define COL_GOLD      0xFEA0

void display_init();
void display_flush();
void display_brightness(uint8_t val);
int  display_get_brightness();