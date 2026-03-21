#pragma once

// ============================================================
//  config.h — все пины и константы в одном месте
// ============================================================

// ===== ПИНЫ SD КАРТЫ (HSPI) =====
#define SD_SCK      14
#define SD_MISO     12
#define SD_MOSI     13
#define SD_CS       27

// ===== K845037 — кнопочный модуль (резисторный делитель, 1 аналоговый пин) =====
//  SW1 = заряженный выстрел  SW2 = огонь  SW3 = лазер  SW4 = щит
#define JOY_PIN     34

// ===== АНАЛОГОВЫЙ ДЖОЙСТИК (оси X и Y) =====
#define JOY_X_PIN   33    // ADC1 — ось X (зарезервирован, сейчас не используется)
#define JOY_Y_PIN   35    // ADC1 — ось Y — движение корабля влево/вправо
#define JOY_BTN_PIN 32    // Цифровой пин кнопки джойстика (центр = Start/Pause)
                          // Подключить: кнопка → GND, пин подтянут через INPUT_PULLUP

// Автокалибровка: при старте считываем центральное положение джойстика
// и используем его как точку отсчёта — убирает дрейф из-за допусков резисторов
#define JOY_CALIB_SAMPLES  32    // сколько замеров усреднять при калибровке
#define JOY_DEADZONE       400   // зона нечувствительности вокруг нуля (±)
#define JOY_INVERT_Y       true  // инвертировать ось Y (вперёд = влево на экране)

// ===== ПОДСВЕТКА ДИСПЛЕЯ =====
#define PIN_BL      15

// ===== ЭКРАН =====
#define SCR_W       170
#define SCR_H       320

// ===== ПОРОГИ ADC K845037 (откалиброваны) =====
// SW1=заряд(0)  SW2=огонь(379)  SW3=щит(1039)  SW4=лазер(1663)
// SW5=резерв(2531)  SW6=кнопка джойстика (цифровой пин)
// Пороги намеренно сдвинуты ближе к более высокой кнопке —
// при быстрых тапах ADC шумит вверх, поэтому SW2 занимает
// диапазон 100..699, SW3 начинается с 700
#define JOY_NONE_MIN  2900
#define JOY_SW5_MIN   2200
#define JOY_SW4_MIN   1450
#define JOY_SW3_MIN    700   // подняли с 710 → меньше ложных срабатываний SW3
#define JOY_SW2_MIN    100   // подняли с 190 → SW2 только явное нажатие
// SW1: всё что ниже JOY_SW2_MIN

// ===== ИГРОВОЙ ЦИКЛ =====
#define TARGET_FPS      30
#define FRAME_MS        (1000 / TARGET_FPS)

// ===== HUD ЗОНЫ =====
#define HUD_TOP_H       18
#define HUD_BOT_H       18
#define GAME_TOP        HUD_TOP_H
#define GAME_BOT        (SCR_H - HUD_BOT_H)
#define GAME_H          (GAME_BOT - GAME_TOP)

// ===== ВРАГИ — ТИПЫ =====
#define ETYPE_BOSS       0   // тяжёлый,  3 HP
#define ETYPE_BUTTERFLY  1   // средний,  2 HP
#define ETYPE_BEE        2   // лёгкий,   1 HP

// ===== ВРАГИ — HP =====
#define HP_BEE          1
#define HP_BUTTERFLY    2
#define HP_BOSS         3

// ===== ВРАГИ — ОЧКИ =====
#define SCORE_BEE         50
#define SCORE_BUTTERFLY   80
#define SCORE_BOSS       150

// ===== ВРАГИ — РАЗМЕРЫ СПРАЙТОВ =====
#define BOSS_W      42
#define BOSS_H      56
#define BUTT_W      48
#define BUTT_H      62
#define BEE_W       35
#define BEE_H       49

// ===== ВРАГИ — ДВИЖЕНИЕ (скролл-шутер: сверху вниз) =====
#define MAX_ENEMIES          7     // максимум врагов на экране
#define MAX_WAVE_SIZE         7     // максимум врагов в одной волне
#define NUM_WAVE_PATTERNS     11     // количество паттернов
#define ENEMY_SPEED_BASE      0.8f  // базовая скорость вниз (px/кадр)
#define ENEMY_SPEED_STAGE     0.12f // прирост скорости за стейдж
#define ENEMY_WIGGLE_AMP      10.0f // амплитуда горизонтального покачивания
#define ENEMY_WIGGLE_SPEED    0.04f // скорость фазы покачивания (рад/кадр)

// ===== ВОЛНЫ =====
#define WAVE_INTERVAL_BASE   140    // кадров между волнами (стейдж 1)
#define WAVE_INTERVAL_MIN     55    // минимальный интервал
#define WAVE_INTERVAL_STAGE   12    // уменьшение интервала за стейдж
#define KILLS_PER_STAGE       12    // убийств до следующего стейджа
#define MAX_STAGE             10

// ===== СТРЕЛЬБА ВРАГОВ =====
#define ENEMY_SHOOT_BASE   70
#define ENEMY_SHOOT_STAGE   8
#define ENEMY_SHOOT_MIN    25

// ===== СКОРОСТЬ ВРАГОВ =====
#define ENEMY_SPEED_BEE        1.8f   // быстрее
#define ENEMY_SPEED_BUTTERFLY  1.0f   // базовая
#define ENEMY_SPEED_BOSS       0.6f   // медленнее
// ===== ИГРОК =====
#define PLAYER_W        48
#define PLAYER_H        36
#define PLAYER_SPEED     3
#define PLAYER_LIVES     3
#define PLAYER_Y        (GAME_BOT - PLAYER_H - 4)
#define PLAYER_INV_FRAMES  90     // кадров неуязвимости после смерти

// ===== ПУЛИ =====
#define MAX_P_BULLETS    5
#define MAX_E_BULLETS    5
#define P_BULLET_SPEED   8
#define E_BULLET_SPEED   3

// ===== ЗАРЯД — CHARGE SHOT (SW5) =====
// Короткое нажатие (< CHARGE_TAP_FRAMES) = обычная пуля
// Долгое удержание = заряженный снаряд:
//   - летит вверх как обычная пуля
//   - при попадании взрывается с радиусом поражения
//   - полный заряд = 2x радиус взрыва и 2x урон по области
#define CHARGE_TAP_FRAMES      8     // граница тап / заряд (кадров)
#define CHARGE_MAX_FRAMES     45     // кадров до полного заряда (1.5 сек)
#define CHARGE_BALL_MIN_R      3     // радиус шара на носу при минимальном заряде
#define CHARGE_BALL_MAX_R      8     // радиус шара при полном заряде
#define CHARGE_PROJ_SPEED      6     // скорость снаряда (px/кадр)
#define CHARGE_EXPLODE_MIN_R  12     // радиус взрыва при минимальном заряде
#define CHARGE_EXPLODE_MAX_R  24     // радиус взрыва при полном заряде (2x)
#define CHARGE_BASE_DAMAGE     2     // урон по области при малом заряде
#define CHARGE_FULL_DAMAGE     3     // урон по области при полном заряде

// ===== ЛАЗЕР (SW3) =====
#define LASER_DURATION_FRAMES  15
#define LASER_WIDTH_MAX         8

// ===== ЩИТ (SW4) =====
// Сфера вокруг корабля — 5 секунд неуязвимости
#define SHIELD_DURATION_FRAMES  150   // 5 секунд при 30fps
#define SHIELD_RADIUS            20   // радиус щита вокруг корабля
#define SHIELD_GROW_FRAMES       10   // кадров анимации появления

// ===== ЗВУК — MAX98357 (I2S) =====
#define I2S_BCLK    26   // Bit clock
#define I2S_LRCLK   25   // Left/Right clock (WS)
#define I2S_DIN     22   // Data in
#define I2S_SAMPLE_RATE  22050  // Гц — достаточно для игровых эффектов
#define STAR_COUNT      60

// ===== НАСТРОЙКИ (меню паузы) =====
#define SETTINGS_VOL_DEFAULT    100   // громкость 0-255
#define SETTINGS_BL_DEFAULT     220   // яркость подсветки 0-255
#define SETTINGS_STEP            10   // шаг регулировки

// ===== SD КАРТА =====
#define HISCORE_PATH    "/hiscore.dat"