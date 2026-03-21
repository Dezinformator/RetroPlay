#pragma once

// ============================================================
//  config.h — все пины и константы
// ============================================================

// ===== ПИНЫ SD КАРТЫ (HSPI) =====
#define SD_SCK      14
#define SD_MISO     12
#define SD_MOSI     13
#define SD_CS       27

// ===== K845037 — кнопочный модуль =====
#define JOY_PIN     34

// ===== АНАЛОГОВЫЙ ДЖОЙСТИК =====
#define JOY_X_PIN   33
#define JOY_Y_PIN   35
#define JOY_BTN_PIN 32
#define JOY_CALIB_SAMPLES  32
#define JOY_DEADZONE       400
#define JOY_INVERT_Y       true

// ===== ПОДСВЕТКА / ЭКРАН =====
#define PIN_BL      15
#define SCR_W       170
#define SCR_H       320

// ===== ПОРОГИ ADC K845037 =====
#define JOY_NONE_MIN  2900
#define JOY_SW5_MIN   2200
#define JOY_SW4_MIN   1450
#define JOY_SW3_MIN    700
#define JOY_SW2_MIN    100

// ===== ИГРОВОЙ ЦИКЛ =====
#define TARGET_FPS      30
#define FRAME_MS        (1000 / TARGET_FPS)

// ===== HUD ЗОНЫ =====
#define HUD_TOP_H       18
#define HUD_BOT_H       18
#define GAME_TOP        HUD_TOP_H
#define GAME_BOT        (SCR_H - HUD_BOT_H)
#define GAME_H          (GAME_BOT - GAME_TOP)

// ===== ТИПЫ ВРАГОВ =====
#define ETYPE_STINGER    0
#define ETYPE_HEAVY      1
#define ETYPE_CRASHER    2
#define ETYPE_BOSS       3

// ===== HP / ОЧКИ =====
#define HP_STINGER      1
#define HP_HEAVY        2
#define HP_CRASHER      3
#define SCORE_STINGER    50
#define SCORE_HEAVY     100
#define SCORE_CRASHER   150
#define SCORE_BOSS     1000

// ===== РАЗМЕРЫ СПРАЙТОВ ВРАГОВ =====
#define STINGER_W   35
#define STINGER_H   49
#define HEAVY_W     42
#define HEAVY_H     56
#define CRASHER_W   48
#define CRASHER_H   62

// ===== РАЗМЕРЫ СПРАЙТОВ БОССА =====
#define BOSS_P1_W       72
#define BOSS_P1_H       89
#define BOSS_P2_W       62
#define BOSS_P2_H       57
#define BOSS_P2_LC_W    54
#define BOSS_P2_LC_H    57
#define BOSS_P2_RC_W    54
#define BOSS_P2_RC_H    57
#define BOSS_P3_W      170
#define BOSS_P3_H      117

// ===== ИГРОК =====
#define PLAYER_W        48
#define PLAYER_H        56
#define PLAYER_SPEED     3
#define PLAYER_LIVES     3
#define PLAYER_INV_FRAMES  90
// PLAYER_Y = GAME_BOT - PLAYER_H - 2  (вычисляется в коде)

// ===== ПУЛИ =====
#define MAX_P_BULLETS        6
#define MAX_E_BULLETS       12
#define P_BULLET_SPEED       8
#define E_BULLET_SPEED       3
#define ENERGY_BULLET_SPEED  4

// ===== ЗАРЯЖЕННЫЙ ВЫСТРЕЛ =====
#define CHARGE_TAP_FRAMES      8
#define CHARGE_MAX_FRAMES     45
#define CHARGE_BALL_MIN_R      3
#define CHARGE_BALL_MAX_R      8
#define CHARGE_PROJ_SPEED      6
#define CHARGE_EXPLODE_MIN_R  12
#define CHARGE_EXPLODE_MAX_R  24
#define CHARGE_BASE_DAMAGE     2
#define CHARGE_FULL_DAMAGE     3

// ===== ЛАЗЕР ИГРОКА (SW4) =====
#define LASER_DURATION_FRAMES  15
#define LASER_WIDTH_MAX         8

// ===== ЩИТ ИГРОКА (SW3) =====
#define SHIELD_DURATION_FRAMES  150
#define SHIELD_RADIUS            22
#define SHIELD_GROW_FRAMES       10

// ===== ПУЛ ОБЪЕКТОВ =====
#define MAX_ENEMIES     12
#define MAX_EXPLOSIONS   8

// ===== АНИМАЦИЯ УРОНА =====
#define HIT_FLASH_FRAMES  6

// ===== КАМИКАДЗЕ =====
#define KAMIKAZE_ACTIVATE_Y      120
#define KAMIKAZE_ACTIVATE_DIST    25

// ===== NASTYA MODE (God Mode) =====
#define NASTYA_SPEED_MULT   2

// ===== БОСС =====
#define BOSS_P1_HP               15
#define BOSS_P2_HP               10
#define BOSS_P3_HP               20
#define BOSS_ENTER_SPEED          0.8f
#define BOSS_LASER_CHARGE_FRAMES  90
#define BOSS_LASER_DURATION       20
#define BOSS_LASER_W              14

// Смещения пушек и ядра (boss.x + offset)
// P1: носовые пушки в нижней части кабины (по анализу спрайта)
// Левая пушка: x=30, правая: x=41, y = нижняя часть спрайта
#define P1_GUN_L_OFFX    30
#define P1_GUN_R_OFFX    41
#define P1_GUN_Y_OFF     (BOSS_P1_H - 4)
// P2: центральная часть (62x57) + боковые пушки (54x57)
// boss.x = SCR_W/2 - BOSS_P2_W/2 = 85 - 31 = 54  (центр экрана)
// Левая пушка рисуется: boss.x - BOSS_P2_LC_W = 54 - 54 = 0
// Правая пушка рисуется: boss.x + BOSS_P2_W   = 54 + 62 = 116
// Полная ширина: 54 + 62 + 54 = 170px (весь экран)
// Огневые точки (абсолютные): left=(62,y+25) right=(125,y+25)
// Смещения от boss.x=54: left=8, right=71
#define BOSS_P2_X_CENTER   54    // boss.x = SCR_W/2 - BOSS_P2_W/2
#define P2_GUN_L_OFFX       8   // огневая точка левая (от boss.x)
#define P2_GUN_R_OFFX      71   // огневая точка правая (от boss.x)
#define P2_GUN_Y_OFF       25   // Y огневых точек (от boss.y)
// P3: лазерное ядро — центр спрайта 170x117
#define P3_CORE_OFFX     (BOSS_P3_W / 2)
#define P3_CORE_Y_OFF    50
// P1 хитбокс кабины — верхняя часть спрайта (кабина/купол)
// Красная рамка по описанию = кабина фазы 1
#define P1_CABIN_X       16    // offset от boss.x
#define P1_CABIN_Y        5    // offset от boss.y
#define P1_CABIN_W       40    // ширина хитбокса
#define P1_CABIN_H       35    // высота хитбокса

// ===== ЗВУК — MAX98357 (I2S) =====
#define I2S_BCLK         26
#define I2S_LRCLK        25
#define I2S_DIN          22
#define I2S_SAMPLE_RATE  22050

// ===== ПРОЧЕЕ =====
#define STAR_COUNT              60
#define SETTINGS_VOL_DEFAULT   100
#define SETTINGS_BL_DEFAULT    220
#define SETTINGS_STEP           10
#define HISCORE_PATH    "/hiscore.dat"