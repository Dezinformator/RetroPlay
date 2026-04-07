#pragma once
#include <Arduino.h>

// ============================================================
//  config.h — ГЛОБАЛЬНЫЕ настройки консоли
//  Этот файл общий для ВСЕХ игр.
//  Игровые константы — в отдельных файлах (sirius_config.h и т.д.)
// ============================================================

// ===== ПИНЫ ЖЕЛЕЗА (общие для всех игр) =====

// SD карта (SPI)
#define SD_SCK      14
#define SD_MISO     12
#define SD_MOSI     13
#define SD_CS       27

// Джойстик
#define JOY_X_PIN   33    // ось X (навигация в меню)
#define JOY_Y_PIN   35    // ось Y (движение корабля)
#define JOY_PIN     34    // K845037 резисторный делитель
#define JOY_BTN_PIN 32    // кнопка джойстика (SW6)

// Джойстик — калибровка
#define JOY_CALIB_SAMPLES  32
#define JOY_DEADZONE       400
#define JOY_INVERT_Y       true

// Дисплей
#define PIN_BL      15    // подсветка
#define SCR_W       170
#define SCR_H       320

// I2S аудио (MAX98357)
#define I2S_BCLK         26
#define I2S_LRCLK        25
#define I2S_DIN          22
#define I2S_SAMPLE_RATE  22050

// ===== ПОРОГИ КНОПОК K845037 (резисторный делитель) =====
#define JOY_NONE_MIN  2900
#define JOY_SW5_MIN   2200
#define JOY_SW4_MIN   1450
#define JOY_SW3_MIN    700
#define JOY_SW2_MIN    100

// ===== ИГРОВОЙ ЦИКЛ (общий для всех игр) =====
#define TARGET_FPS      30
#define FRAME_MS        (1000 / TARGET_FPS)

// HUD зоны (верхняя и нижняя панели)
#define HUD_TOP_H       18
#define HUD_BOT_H       18
#define GAME_TOP        HUD_TOP_H
#define GAME_BOT        (SCR_H - HUD_BOT_H)
#define GAME_H          (GAME_BOT - GAME_TOP)

// ===== ОБЩИЕ НАСТРОЙКИ =====
#define STAR_COUNT              60
#define SETTINGS_VOL_DEFAULT   100
#define SETTINGS_BL_DEFAULT    220
#define SETTINGS_STEP           10
#define HISCORE_PATH    "/hiscore.dat"

