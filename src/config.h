#pragma once
#include <Arduino.h>

// ===== ПИНЫ =====
#define SD_SCK      14
#define SD_MISO     12
#define SD_MOSI     13
#define SD_CS       27
#define JOY_X_PIN   33
#define JOY_Y_PIN   35
#define JOY_PIN     34
#define JOY_BTN_PIN 32
#define JOY_CALIB_SAMPLES  32
#define JOY_DEADZONE       400
#define JOY_INVERT_Y       true
#define PIN_BL      15
#define SCR_W       170
#define SCR_H       320
#define JOY_NONE_MIN  2900
#define JOY_SW5_MIN   2200
#define JOY_SW4_MIN   1450
#define JOY_SW3_MIN    700
#define JOY_SW2_MIN    100

// ===== ИГРОВОЙ ЦИКЛ =====
#define TARGET_FPS      30
#define FRAME_MS        (1000 / TARGET_FPS)
#define HUD_TOP_H       18
#define HUD_BOT_H       18
#define GAME_TOP        HUD_TOP_H
#define GAME_BOT        (SCR_H - HUD_BOT_H)
#define GAME_H          (GAME_BOT - GAME_TOP)

// ===== ТИПЫ ВРАГОВ =====
#define ETYPE_A_STINGER   0
#define ETYPE_STRIDER     1
#define ETYPE_OCTOPUS     2
#define ETYPE_COUNT       3

static inline uint8_t  ENEMY_W(uint8_t t)     { static const uint8_t  v[]={24,24,32}; return t<3?v[t]:24; }
static inline uint8_t  ENEMY_H(uint8_t t)     { static const uint8_t  v[]={24,24,32}; return t<3?v[t]:24; }
static inline int8_t   ENEMY_HP(uint8_t t)    { static const int8_t   v[]={ 1, 1, 3}; return t<3?v[t]:1;  }
static inline uint16_t ENEMY_SCORE(uint8_t t) { static const uint16_t v[]={80,100,300}; return t<3?v[t]:50; }

// ===== ИГРОК =====
#define PLAYER_W        32
#define PLAYER_H        50
#define PLAYER_SPEED     3
#define PLAYER_LIVES     3
#define PLAYER_INV_FRAMES  90

// Автострельба при зажатой кнопке
#define AUTO_FIRE_INTERVAL   14   // кадров между выстрелами (обычная скорость)
#define RAPID_FIRE_INTERVAL   5   // с бонусом rapid

// Скорость пуль — снижена для баланса
#define P_BULLET_SPEED       7    // было 9
#define E_BULLET_SPEED       2
#define ENERGY_BULLET_SPEED  2

// ===== ЛАЗЕР =====
#define LASER_WIDTH             6
#define LASER_TICK_INTERVAL     4
#define LASER_COOLDOWN         25
#define LASER_TICKS_PER_BURST  15

// ===== CROSSED =====
#define CROSSED_SPEED        4.0f
#define CROSSED_FRAMES       6

// ===== ПУЛИ =====
#define MAX_P_BULLETS        8
#define MAX_E_BULLETS       10

// ===== БОНУСЫ =====
#define MAX_POWERUPS          4
#define POWERUP_SPEED       1.0f
#define MAX_BOMBS             3

// Типы бонусов
#define PU_3WAY         0   // тройной выстрел (до конца уровня/смерти)
#define PU_BOMB         1   // бомба (накапливается до 3х)
#define PU_BONUS_PTS    2   // x2 очки (временный)
#define PU_COIN         3   // +200 очков
#define PU_EXTRA_LIFE   4   // +1 жизнь
#define PU_LASER        5   // лазер (до конца уровня/смерти)
#define PU_RAPID        6   // скорострельность (до конца уровня/смерти)
#define PU_SHIELD       7   // щит (до первого попадания)
#define PU_SPEEDUP      8   // ускорение (временный)
#define PU_CROSSED      9   // crossed шары (до конца уровня/смерти)
#define PU_COUNT       10

#define PU_DURATION_BONUS_PTS  450
#define PU_DURATION_SPEEDUP    300

// Размеры спрайтов бонусов
static inline uint8_t PU_W(uint8_t t) {
    static const uint8_t v[]={32,24,24,24,24,24,24,24,24,24};
    return t<PU_COUNT?v[t]:24;
}
static inline uint8_t PU_H(uint8_t t) {
    static const uint8_t v[]={28,17,24,24,23,24,24,27,35,24};
    return t<PU_COUNT?v[t]:24;
}

// Шанс выпадения — управляется логикой в sirius.cpp (взвешенный выбор)

// ===== ПУЛ =====
#define MAX_ENEMIES     10
#define MAX_EXPLOSIONS   8
#define MAX_P_CROSSED    4   // одновременно летящих crossed
#define HIT_FLASH_FRAMES 6

// ===== ФОРМАЦИЯ A-STINGER =====
#define STINGER_HOLD_Y     (GAME_TOP + 30)
#define STINGER_DIVE_SPD    5.0f
#define STINGER_RETURN_SPD  3.0f
#define STINGER_SPACING    28

// ===== ПРОЧЕЕ =====
#define NASTYA_SPEED_MULT   2
#define I2S_BCLK         26
#define I2S_LRCLK        25
#define I2S_DIN          22
#define I2S_SAMPLE_RATE  22050
#define STAR_COUNT              60
#define SETTINGS_VOL_DEFAULT   100
#define SETTINGS_BL_DEFAULT    220
#define SETTINGS_STEP           10
#define HISCORE_PATH    "/hiscore.dat"