#pragma once
#include <Arduino.h>
#include "config.h"

// ============================================================
//  tetris_config.h — константы игры TETRIS
// ============================================================

// ═══════════════════════════════════════════════════════════
//  РАЗМЕРЫ ИГРОВОГО ПОЛЯ
// ═══════════════════════════════════════════════════════════

#define TET_COLS        10      // Количество столбцов
#define TET_ROWS        20      // Количество строк
#define TET_CELL        12      // Размер клетки (px)
#define TET_FIELD_X     14      // X позиция поля
#define TET_FIELD_Y     18      // Y позиция поля

// ═══════════════════════════════════════════════════════════
//  КООРДИНАТЫ UI ЭЛЕМЕНТОВ
// ═══════════════════════════════════════════════════════════

#define TET_NEXT_X      147
#define TET_NEXT_Y      32
#define TET_NEXT_W      23
#define TET_NEXT_H      24

#define TET_LVL_X       147
#define TET_LVL_Y       78
#define TET_LVL_W       23
#define TET_LVL_H       11

#define TET_LINES_X     148
#define TET_LINES_Y     106
#define TET_LINES_W     22
#define TET_LINES_H     11

#define TET_HI_X        14
#define TET_HI_Y        300
#define TET_HI_W        65
#define TET_HI_H        13

#define TET_SC_X        93
#define TET_SC_Y        300
#define TET_SC_W        66
#define TET_SC_H        13

// ═══════════════════════════════════════════════════════════
//  ПАРАМЕТРЫ ГЕЙМПЛЕЯ
// ═══════════════════════════════════════════════════════════

#define TET_FALL_FRAMES_BASE   30
#define TET_FALL_FRAMES_MIN     4
#define TET_SOFT_DROP_FRAMES    2
#define TET_LOCK_DELAY_FRAMES  15
#define TET_MOVE_DELAY_MS      120
#define TET_LINES_PER_LEVEL     10
#define TET_MAX_LEVEL           15

// ═══════════════════════════════════════════════════════════
//  ЦВЕТА БЛОКОВ (RGB565)
// ═══════════════════════════════════════════════════════════

#define TET_COLOR_EMPTY     0x0000
#define TET_COLOR_I         0x07FF  // голубой
#define TET_COLOR_O         0xFFE0  // жёлтый
#define TET_COLOR_T         0xF81F  // яркий пурпурный (ИЗМЕНЕНО)
#define TET_COLOR_S         0x07E0  // зелёный
#define TET_COLOR_Z         0xF800  // красный
#define TET_COLOR_J         0x001F  // синий
#define TET_COLOR_L         0xFD20  // оранжевый
#define TET_COLOR_GHOST     0xFFFF  // белый (ИЗМЕНЕНО)

// ═══════════════════════════════════════════════════════════
//  АНИМАЦИЯ ДИОДОВ
// ═══════════════════════════════════════════════════════════

#define TET_GDIODE_X        25
#define TET_GDIODE_Y        265
#define TET_GDIODE_R        6

#define TET_RDIODE_X        145
#define TET_RDIODE_Y        260
#define TET_RDIODE_R        5

#define TET_DIODE_GLOW_FRAMES  12