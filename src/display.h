#pragma once
#include <TFT_eSPI.h>

// ============================================================
//  display.h — графический движок
//  Использует TFT_eSprite как полноэкранный фреймбуфер (170x320).
//  Всё рисуется в fb (в RAM), потом одним вызовом display_flush()
//  отправляется на экран — без мерцания.
// ============================================================

// Глобальные объекты — доступны во всех файлах через extern
extern TFT_eSPI tft;
extern TFT_eSprite fb;   // фреймбуфер 170×320 (108KB в RAM)

// ===== Цветовая палитра (RGB565) =====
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

// ===== Функции =====
void display_init();

// Скопировать фреймбуфер на физический дисплей
void display_flush();

// Установить яркость подсветки (0–255)
void display_brightness(uint8_t val);
