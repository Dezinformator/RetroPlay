#include <Arduino.h>
#include "corgi_dash.h"
#include "corgi_sprites.h"
#include "enemy_sprites.h"
#include "bonus_sprites.h"
#include "corgi_audio.h"
#include "../../config.h"
#include "../../display.h"
#include "../../joystick.h"
#include "../../sdcard.h"


// ============================================================
//  corgi_dash.cpp — TOP-DOWN РАННЕР ПРО КОРГИ
//
//  ВРАГИ:
//    - Вороны (летят перпендикулярно, наносят урон + замедление)
//
//  ПРЕПЯТСТВИЯ:
//    - Куст (сильное замедление, короткое)
//    - Конус (слабое замедление + урон)
//    - Лужа (среднее замедление, долгое)
//
//  БОНУСЫ:
//    - Косточка (+50), Игрушка (+100), Еда (+HP), Ускорение (x1.5)
//
//  ФИЧИ:
//    - Меню паузы (звук, яркость)
//    - Nastya Mode (god mode без урона)
//    - Звуки через I2S
// ============================================================

// ===== КОНСТАНТЫ =====
#define NUM_LANES       3
#define LANE_WIDTH      45
#define ROAD_WIDTH      (NUM_LANES * LANE_WIDTH)
#define ROAD_LEFT       ((SCR_W - ROAD_WIDTH) / 2)

#define CORGI_BASE_Y    (GAME_BOT - 35)  // корги в самом низу экрана
#define CORGI_MOVE_RANGE 40              // диапазон движения вверх/вниз
#define CORGI_HITBOX_W  24               // хитбокс корги: 24x50 от морды до тела
#define CORGI_HITBOX_H  50
#define JUMP_HEIGHT     45               // высота прыжка (было 30)
#define JUMP_DURATION   28               // кадров на прыжок (было 18) - дольше в воздухе

#define CROW_SPEED      1.8f              // скорость ворон
#define CAT_SPEED       3.5f              // скорость кошек (бегут сверху вниз)
#define DOG_SPEED       2.5f              // скорость собак (двигаются со скоростью дороги)

#define SCROLL_SPEED_START  4.0f
#define SCROLL_SPEED_MAX    9.0f
#define SCROLL_BOOST        1.5f
#define SPEED_INCREMENT     0.004f

#define MAX_BONUSES      6
#define MAX_ENEMIES      4   // вороны
#define MAX_OBSTACLES    6   // препятствия на дороге
#define SPAWN_INTERVAL   50
#define ROAD_SEGMENTS    10

#define MAX_HP          3
#define HP_BAR_WIDTH    100
#define HP_BAR_HEIGHT   8

// Типы бонусов
#define BONUS_BONE      0
#define BONUS_TOY       1
#define BONUS_FOOD      2
#define BONUS_SPEEDUP   3

// Типы препятствий
#define OBS_BUSH        0   // сильное замедление (0.3x), 90 кадров
#define OBS_CONE        1   // слабое замедление (0.7x) + урон, 60 кадров
#define OBS_PUDDLE      2   // среднее замедление (0.5x), 120 кадров

// Эффекты замедления
#define BUSH_SLOW       0.3f
#define BUSH_DURATION   90
#define CONE_SLOW       0.7f
#define CONE_DURATION   60
#define PUDDLE_SLOW     0.5f
#define PUDDLE_DURATION 120
#define CROW_SLOW       0.6f
#define CROW_DURATION   90

#define SPEEDUP_DURATION  180
#define INVULN_FRAMES     60  // неуязвимость после урона

// ===== СТРУКТУРЫ =====
struct Bonus {
    bool   active;
    uint8_t type;
    int8_t lane;
    float  y;
};

struct Obstacle {
    bool   active;
    uint8_t type;
    int8_t lane;
    float  y;
};

// Типы врагов
#define ENEMY_CROW      0
#define ENEMY_CAT       1
#define ENEMY_DOG       2

// Состояния собаки
#define DOG_STATE_BARKING   0   // лает на месте
#define DOG_STATE_JUMPING   1   // прыгает на соседнюю полосу

struct Enemy {
    bool   active;
    uint8_t type;        // тип врага (ворона, кошка, собака)
    float  x;
    float  y;
    bool   leftToRight;  // направление полёта (для ворон) / прыжка (для собак)
    int8_t lane;         // полоса (для кошек и собак)
    int8_t targetLane;   // целевая полоса (для кошек и собак)
    float  laneOffset;   // смещение между полосами (для кошек и собак)
    int    animFrame;    // кадр анимации
    float  zigzagPhase;  // фаза зигзага для sin-волны (вороны)
    uint8_t dogState;    // состояние собаки (BARKING/JUMPING)
    uint32_t dogStateTimer; // таймер смены состояния собаки
};

// ===== СОСТОЯНИЕ ИГРЫ =====
enum GameState { STATE_PLAYING, STATE_PAUSED, STATE_GAMEOVER, STATE_EXIT };

static GameState state       = STATE_PLAYING;
static int8_t    corgiLane   = 1;
static int8_t    targetLane  = 1;
static float     laneOffset  = 0.0f;
static float     corgiYOffset = 0.0f;  // вертикальное смещение от базовой позиции
static int       jumpFrame   = 0;
static int       animFrame   = 0;
static int       hp          = MAX_HP;
static uint32_t  score       = 0;
static uint32_t  hiscore     = 0;
static float     scrollSpeed = SCROLL_SPEED_START;
static float     currentSpeed = SCROLL_SPEED_START;
static uint32_t  frameCount  = 0;
static int       spawnTimer  = SPAWN_INTERVAL;
static float     roadOffset  = 0.0f;

// Дебаффы
static int       speedupTimer = 0;
static int       slowTimer    = 0;      // таймер замедления
static float     slowMultiplier = 1.0f; // текущий множитель замедления
static int       invulnTimer  = 0;      // неуязвимость

// Nastya Mode
static bool      nastyaMode   = false;

// Pause Menu
static int       pauseSelection = 0;  // 0=Continue, 1=Volume, 2=Brightness, 3=Nastya, 4=Exit

static Bonus     bonuses[MAX_BONUSES];
static Obstacle  obstacles[MAX_OBSTACLES];
static Enemy     enemies[MAX_ENEMIES];

static uint32_t  deathFrame = 0;
static uint32_t  lastLaneChange = 0;

// ===== ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ =====

static int getLaneX(int8_t lane) {
    return ROAD_LEFT + lane * LANE_WIDTH + LANE_WIDTH / 2;
}

static void drawSprite(int x, int y, const uint16_t* sprite, uint16_t w, uint16_t h) {
    for (uint16_t sy = 0; sy < h; sy++) {
        for (uint16_t sx = 0; sx < w; sx++) {
            uint16_t color = pgm_read_word(&sprite[sy * w + sx]);
            if (color != 0x0000) {
                int px = x + sx;
                int py = y + sy;
                if (px >= 0 && px < SCR_W && py >= GAME_TOP && py < GAME_BOT) {
                    fb.drawPixel(px, py, color);
                }
            }
        }
    }
}

static void spawnBonus() {
    for (int i = 0; i < MAX_BONUSES; i++) {
        if (!bonuses[i].active) {
            // Пробуем найти безопасную позицию (не рядом с препятствиями)
            int8_t safeLane = random(3);
            float safeY = GAME_TOP - 30;
            
            // Проверяем ВСЕ активные препятствия - минимум 150px расстояние
            bool tooClose = false;
            for (int j = 0; j < MAX_OBSTACLES; j++) {
                if (!obstacles[j].active) continue;
                // Проверяем как по полосе, так и по расстоянию Y
                if (obstacles[j].lane == safeLane && abs((int)(obstacles[j].y - safeY)) < 150) {
                    tooClose = true;
                    break;
                }
                // Дополнительная проверка соседних полос на близкое расстояние
                if (abs(obstacles[j].lane - safeLane) == 1 && abs((int)(obstacles[j].y - safeY)) < 100) {
                    tooClose = true;
                    break;
                }
            }
            
            // Если рядом препятствие - не спавним бонус (попробуем в следующий раз)
            if (tooClose) break;
            
            bonuses[i].active = true;
            bonuses[i].lane = safeLane;
            bonuses[i].y = safeY;
            int rnd = random(100);
            if (rnd < 40)      bonuses[i].type = BONUS_BONE;
            else if (rnd < 70) bonuses[i].type = BONUS_TOY;
            else if (rnd < 90) bonuses[i].type = BONUS_FOOD;
            else               bonuses[i].type = BONUS_SPEEDUP;
            break;
        }
    }
}

static void spawnObstacle() {
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (!obstacles[i].active) {
            obstacles[i].active = true;
            obstacles[i].lane = random(3);
            obstacles[i].y = GAME_TOP - 40;
            obstacles[i].type = random(3);  // bush, cone, puddle
            break;
        }
    }
}

static void spawnEnemy() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) {
            enemies[i].active = true;
            
            // Случайный выбор: ворона, кошка или собака (33% каждый)
            int enemyType = random(3);
            
            if (enemyType == 0) {
                // ВОРОНА - летит перпендикулярно с зигзагом
                enemies[i].type = ENEMY_CROW;
                enemies[i].leftToRight = random(2) == 0;
                enemies[i].x = enemies[i].leftToRight ? -40 : SCR_W + 40;
                enemies[i].y = GAME_TOP + 30 + random(GAME_H - 60);
                enemies[i].zigzagPhase = 0.0f;
                
            } else if (enemyType == 1) {
                // КОШКА - бежит сверху вниз, может менять полосу
                enemies[i].type = ENEMY_CAT;
                enemies[i].lane = random(3);
                enemies[i].targetLane = enemies[i].lane;
                enemies[i].laneOffset = 0.0f;
                enemies[i].y = GAME_TOP - 40;
                enemies[i].x = getLaneX(enemies[i].lane);
                
            } else {
                // СОБАКА - стоит, лает, прыгает на соседнюю полосу
                enemies[i].type = ENEMY_DOG;
                enemies[i].lane = random(3);
                enemies[i].targetLane = enemies[i].lane;
                enemies[i].laneOffset = 0.0f;
                enemies[i].y = GAME_TOP - 40;
                enemies[i].x = getLaneX(enemies[i].lane);
                enemies[i].dogState = DOG_STATE_BARKING;
                enemies[i].dogStateTimer = millis() + 800 + random(600); // лает 0.8-1.4 сек
                enemies[i].leftToRight = random(2) == 0; // направление будущего прыжка
            }
            
            enemies[i].animFrame = 0;
            break;
        }
    }
}

static void applySlow(float multiplier, int duration) {
    // Применяем только если новое замедление сильнее
    if (multiplier < slowMultiplier || slowTimer == 0) {
        slowMultiplier = multiplier;
        slowTimer = duration;
    }
}

static void takeDamage() {
    if (nastyaMode || invulnTimer > 0) return;  // Nastya Mode или неуязвимость
    hp--;
    invulnTimer = INVULN_FRAMES;
    corgi_audio_play(CORGI_SFX_HIT);
    if (hp <= 0) {
        state = STATE_GAMEOVER;
        deathFrame = millis();
        if (score > hiscore) {
            hiscore = score;
            sdcard_save_hiscore(hiscore);
        }
        corgi_audio_play(CORGI_SFX_GAME_OVER);
    }
}

// ===== ИНИЦИАЛИЗАЦИЯ =====
void corgi_init() {
    Serial.println("[CORGI] Старт игры");
    
    state = STATE_PLAYING;
    corgiLane = 1;
    targetLane = 1;
    laneOffset = 0.0f;
    corgiYOffset = 0.0f;
    jumpFrame = 0;
    animFrame = 0;
    hp = MAX_HP;
    score = 0;
    scrollSpeed = SCROLL_SPEED_START;
    currentSpeed = SCROLL_SPEED_START;
    frameCount = 0;
    spawnTimer = SPAWN_INTERVAL;
    roadOffset = 0.0f;
    deathFrame = 0;
    lastLaneChange = 0;
    speedupTimer = 0;
    slowTimer = 0;
    slowMultiplier = 1.0f;
    invulnTimer = 0;
    nastyaMode = false;
    pauseSelection = 0;

    for (int i = 0; i < MAX_BONUSES; i++) bonuses[i].active = false;
    for (int i = 0; i < MAX_OBSTACLES; i++) obstacles[i].active = false;
    for (int i = 0; i < MAX_ENEMIES; i++) enemies[i].active = false;

    hiscore = sdcard_load_hiscore();
    
    // Инициализация звуковой системы игры
    corgi_audio_init();
}

// ===== ОБНОВЛЕНИЕ ЛОГИКИ =====
void corgi_update() {
    // ── Game Over ──
    if (state == STATE_GAMEOVER) {
        if (joystick_just_pressed(BTN_SW6) || joystick_just_pressed(BTN_SW2)) {
            if (millis() - deathFrame > 1000) {
                state = STATE_EXIT;
            }
        }
        return;
    }

    // ── Pause Menu ──
    if (state == STATE_PAUSED) {
        static uint32_t lastNav = 0;
        int nav = joystick_axis_y();  // ось X джойстика для навигации вверх/вниз по меню
        if (millis() - lastNav > 200 && nav != 0) {
            pauseSelection = constrain(pauseSelection + nav, 0, 4);
            lastNav = millis();
        }

        // Регулировка звука/яркости
        static uint32_t lastAdj = 0;
        if (millis() - lastAdj > 100) {
            int adj = joystick_axis_x();  // ось Y джойстика для изменения значений влево/вправо
            if (adj != 0) {
                if (pauseSelection == 1) {  // Volume
                    corgi_audio_set_volume(constrain(corgi_audio_get_volume() + adj * 10, 0, 255));
                } else if (pauseSelection == 2) {  // Brightness
                    display_brightness(constrain(display_get_brightness() + adj * 10, 0, 255));
                }
                lastAdj = millis();
            }
        }

        if (joystick_just_pressed(BTN_SW6) || joystick_just_pressed(BTN_SW2)) {
            if (pauseSelection == 0) {  // Continue
                state = STATE_PLAYING;
            } else if (pauseSelection == 3) {  // Nastya Mode
                nastyaMode = !nastyaMode;
            } else if (pauseSelection == 4) {  // Exit
                state = STATE_EXIT;
            }
        }
        return;
    }

    if (state == STATE_EXIT) return;

    // ── Пауза через SW6 ──
    if (joystick_just_pressed(BTN_SW6)) {
        state = STATE_PAUSED;
        pauseSelection = 0;
        return;
    }

    frameCount++;
    
    if (frameCount % 5 == 0) animFrame = (animFrame + 1) % 4;

    // Вычисляем текущую скорость с учётом бустов/дебаффов
    float baseSpeed = scrollSpeed;
    if (speedupTimer > 0) {
        speedupTimer--;
        baseSpeed *= SCROLL_BOOST;
    }
    if (slowTimer > 0) {
        slowTimer--;
        baseSpeed *= slowMultiplier;
    } else {
        slowMultiplier = 1.0f;  // сброс замедления
    }
    currentSpeed = baseSpeed;

    if (invulnTimer > 0) invulnTimer--;

    roadOffset += currentSpeed;
    if (roadOffset >= 40.0f) roadOffset -= 40.0f;

    // ── Управление: смена полосы (влево/вправо) ──
    int joyX = joystick_axis_x();  // ось Y джойстика для влево/вправо
    if (millis() - lastLaneChange > 200) {
        if (joyX < 0 && targetLane > 0) {
            targetLane--;
            lastLaneChange = millis();
        } else if (joyX > 0 && targetLane < NUM_LANES - 1) {
            targetLane++;
            lastLaneChange = millis();
        }
    }

    // Плавный переход между полосами
    if (corgiLane < targetLane) {
        laneOffset += 0.3f;
        if (laneOffset >= 1.0f) {
            corgiLane++;
            laneOffset = 0.0f;
        }
    } else if (corgiLane > targetLane) {
        laneOffset -= 0.3f;
        if (laneOffset <= -1.0f) {
            corgiLane--;
            laneOffset = 0.0f;
        }
    }

    // ── Управление: вертикальное движение (вверх/вниз) ──
    int joyY = joystick_axis_y();  // ось X джойстика для вверх/вниз
    if (joyY < 0) {
        corgiYOffset -= 2.0f;  // вверх
    } else if (joyY > 0) {
        corgiYOffset += 2.0f;  // вниз
    }
    // Ограничиваем диапазон движения
    corgiYOffset = constrain(corgiYOffset, -CORGI_MOVE_RANGE, CORGI_MOVE_RANGE);

    // ── Прыжок ──
    if (joystick_just_pressed(BTN_SW2) && jumpFrame == 0) {
        jumpFrame = 1;
        corgi_audio_play(CORGI_SFX_JUMP);
    }
    if (jumpFrame > 0) {
        jumpFrame++;
        if (jumpFrame > JUMP_DURATION) jumpFrame = 0;
    }

    scrollSpeed += SPEED_INCREMENT;
    if (scrollSpeed > SCROLL_SPEED_MAX) scrollSpeed = SCROLL_SPEED_MAX;

    // ── Спавн ──
    spawnTimer--;
    if (spawnTimer <= 0) {
        if (random(100) < 50) spawnBonus();
        if (random(100) < 40) spawnObstacle();
        if (random(100) < 15) spawnEnemy();  // вороны реже (было 30%)
        spawnTimer = SPAWN_INTERVAL - (int)(scrollSpeed * 2);
        if (spawnTimer < 30) spawnTimer = 30;
    }

    // ── Обновление бонусов ──
    for (int i = 0; i < MAX_BONUSES; i++) {
        if (!bonuses[i].active) continue;
        bonuses[i].y += currentSpeed;
        if (bonuses[i].y > GAME_BOT) {
            bonuses[i].active = false;
            continue;
        }

        bool collected = false;
        int corgiCurrentY = CORGI_BASE_Y + (int)corgiYOffset;  // текущая Y позиция корги
        
        // Хитбокс корги: фиксированный 24x50 от морды до тела
        // Вертикальная проверка: ±(CORGI_HITBOX_H/2) = ±25px
        if (laneOffset == 0.0f) {
            if (bonuses[i].lane == corgiLane && abs((int)(bonuses[i].y - corgiCurrentY)) < (CORGI_HITBOX_H / 2)) {
                collected = true;
            }
        } else {
            if ((bonuses[i].lane == corgiLane || bonuses[i].lane == targetLane) &&
                abs((int)(bonuses[i].y - corgiCurrentY)) < (CORGI_HITBOX_H / 2)) {
                collected = true;
            }
        }

        if (collected) {
            bonuses[i].active = false;
            if (bonuses[i].type == BONUS_BONE) {
                score += 50;
                corgi_audio_play(CORGI_SFX_COLLECT);
            } else if (bonuses[i].type == BONUS_TOY) {
                score += 100;
                corgi_audio_play(CORGI_SFX_COLLECT);
            } else if (bonuses[i].type == BONUS_FOOD) {
                if (hp < MAX_HP) hp++;
                corgi_audio_play(CORGI_SFX_COLLECT);
            } else if (bonuses[i].type == BONUS_SPEEDUP) {
                speedupTimer = SPEEDUP_DURATION;
                slowTimer = 0;  // сбрасываем замедление
                slowMultiplier = 1.0f;
                corgi_audio_play(CORGI_SFX_LEVEL_UP);
            }
        }
    }

    // ── Обновление препятствий ──
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (!obstacles[i].active) continue;
        obstacles[i].y += currentSpeed;
        if (obstacles[i].y > GAME_BOT) {
            obstacles[i].active = false;
            continue;
        }

        bool hit = false;
        int corgiCurrentY = CORGI_BASE_Y + (int)corgiYOffset;  // текущая Y позиция корги
        
        // Хитбокс корги: фиксированный 24x50 от морды до тела
        // Вертикальная проверка: ±(CORGI_HITBOX_H/2) = ±25px
        // В прыжке не проверяем столкновения с низкими препятствиями
        bool inJump = (jumpFrame > 0 && jumpFrame < JUMP_DURATION);
        
        if (laneOffset == 0.0f) {
            if (obstacles[i].lane == corgiLane && abs((int)(obstacles[i].y - corgiCurrentY)) < (CORGI_HITBOX_H / 2)) {
                // В прыжке можем перепрыгнуть кусты и лужи
                if (!inJump || obstacles[i].type == OBS_CONE) {
                    hit = true;
                }
            }
        } else {
            if ((obstacles[i].lane == corgiLane || obstacles[i].lane == targetLane) &&
                abs((int)(obstacles[i].y - corgiCurrentY)) < (CORGI_HITBOX_H / 2)) {
                if (!inJump || obstacles[i].type == OBS_CONE) {
                    hit = true;
                }
            }
        }

        if (hit) {
            obstacles[i].active = false;
            if (obstacles[i].type == OBS_BUSH) {
                applySlow(BUSH_SLOW, BUSH_DURATION);
            } else if (obstacles[i].type == OBS_CONE) {
                applySlow(CONE_SLOW, CONE_DURATION);
                takeDamage();
            } else if (obstacles[i].type == OBS_PUDDLE) {
                applySlow(PUDDLE_SLOW, PUDDLE_DURATION);
            }
        }
    }

    // ── Обновление врагов (вороны и кошки) ──
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) continue;

        if (enemies[i].type == ENEMY_CROW) {
            // ═══ ВОРОНА ═══
            // Движение перпендикулярно с зигзагом
            if (enemies[i].leftToRight) {
                enemies[i].x += CROW_SPEED;
                if (enemies[i].x > SCR_W + 80) {
                    enemies[i].active = false;
                    continue;
                }
            } else {
                enemies[i].x -= CROW_SPEED;
                if (enemies[i].x < -80) {
                    enemies[i].active = false;
                    continue;
                }
            }

            // Зигзаг движения
            enemies[i].zigzagPhase += 0.12f;
            float zigzagOffset = sin(enemies[i].zigzagPhase) * 15.0f;
            enemies[i].y += zigzagOffset * 0.3f;
            enemies[i].y = constrain(enemies[i].y, GAME_TOP + 20, GAME_BOT - 20);

            // Анимация ворон (4 кадра)
            if (frameCount % 6 == 0) {
                enemies[i].animFrame = (enemies[i].animFrame + 1) % 4;
            }
            
        } else if (enemies[i].type == ENEMY_CAT) {
            // ═══ КОШКА ═══
            // Движение сверху вниз
            enemies[i].y += CAT_SPEED;
            if (enemies[i].y > GAME_BOT + 40) {
                enemies[i].active = false;
                continue;
            }

            // Смена полосы (как у корги)
            static uint32_t lastCatLaneChange[MAX_ENEMIES] = {0};
            if (millis() - lastCatLaneChange[i] > 800 && random(100) < 30) {
                // Случайная смена полосы
                int newLane = enemies[i].targetLane + (random(2) == 0 ? -1 : 1);
                if (newLane >= 0 && newLane < NUM_LANES) {
                    enemies[i].targetLane = newLane;
                    lastCatLaneChange[i] = millis();
                }
            }

            // Плавный переход между полосами
            if (enemies[i].lane < enemies[i].targetLane) {
                enemies[i].laneOffset += 0.15f;
                if (enemies[i].laneOffset >= 1.0f) {
                    enemies[i].lane++;
                    enemies[i].laneOffset = 0.0f;
                }
            } else if (enemies[i].lane > enemies[i].targetLane) {
                enemies[i].laneOffset -= 0.15f;
                if (enemies[i].laneOffset <= -1.0f) {
                    enemies[i].lane--;
                    enemies[i].laneOffset = 0.0f;
                }
            }

            // Обновление X позиции
            enemies[i].x = getLaneX(enemies[i].lane);
            if (enemies[i].laneOffset != 0.0f) {
                enemies[i].x = getLaneX(enemies[i].lane) * (1.0f - abs(enemies[i].laneOffset)) +
                               getLaneX(enemies[i].targetLane) * abs(enemies[i].laneOffset);
            }

            // Анимация кошки (5 кадров)
            if (frameCount % 5 == 0) {
                enemies[i].animFrame = (enemies[i].animFrame + 1) % 5;
            }
            
        } else if (enemies[i].type == ENEMY_DOG) {
            // ═══ СОБАКА ═══
            // Движение сверху вниз со скоростью дороги
            enemies[i].y += currentSpeed;
            if (enemies[i].y > GAME_BOT + 40) {
                enemies[i].active = false;
                continue;
            }

            // Автомат состояний: ЛАЕТ → ПРЫГАЕТ → ЛАЕТ
            if (enemies[i].dogState == DOG_STATE_BARKING) {
                // Анимация лая (2 кадра)
                if (frameCount % 8 == 0) {
                    enemies[i].animFrame = (enemies[i].animFrame + 1) % 2;
                }
                
                // Проверяем, пора ли прыгать
                if (millis() > enemies[i].dogStateTimer) {
                    // Выбираем соседнюю полосу для прыжка
                    if (enemies[i].leftToRight) {
                        // Прыжок вправо
                        if (enemies[i].lane < NUM_LANES - 1) {
                            enemies[i].targetLane = enemies[i].lane + 1;
                            enemies[i].dogState = DOG_STATE_JUMPING;
                            enemies[i].animFrame = 0;
                            enemies[i].laneOffset = 0.0f;
                        } else {
                            // Уже на правой полосе - меняем направление
                            enemies[i].leftToRight = false;
                        }
                    } else {
                        // Прыжок влево
                        if (enemies[i].lane > 0) {
                            enemies[i].targetLane = enemies[i].lane - 1;
                            enemies[i].dogState = DOG_STATE_JUMPING;
                            enemies[i].animFrame = 0;
                            enemies[i].laneOffset = 0.0f;
                        } else {
                            // Уже на левой полосе - меняем направление
                            enemies[i].leftToRight = true;
                        }
                    }
                }
                
            } else if (enemies[i].dogState == DOG_STATE_JUMPING) {
                // Анимация прыжка (4 кадра, проигрывается один раз)
                static int jumpFrameCounter[MAX_ENEMIES] = {0};
                if (frameCount % 4 == 0) {
                    jumpFrameCounter[i]++;
                    if (jumpFrameCounter[i] < 4) {
                        enemies[i].animFrame = jumpFrameCounter[i];
                    } else {
                        // Прыжок закончен
                        jumpFrameCounter[i] = 0;
                        enemies[i].lane = enemies[i].targetLane;
                        enemies[i].laneOffset = 0.0f;
                        enemies[i].dogState = DOG_STATE_BARKING;
                        enemies[i].animFrame = 0;
                        enemies[i].dogStateTimer = millis() + 800 + random(600);
                        // Случайно меняем направление следующего прыжка
                        if (random(100) < 50) {
                            enemies[i].leftToRight = !enemies[i].leftToRight;
                        }
                    }
                }
                
                // Плавное перемещение между полосами во время прыжка
                if (enemies[i].lane < enemies[i].targetLane) {
                    enemies[i].laneOffset += 0.25f;
                    if (enemies[i].laneOffset >= 1.0f) {
                        enemies[i].laneOffset = 1.0f;
                    }
                } else if (enemies[i].lane > enemies[i].targetLane) {
                    enemies[i].laneOffset -= 0.25f;
                    if (enemies[i].laneOffset <= -1.0f) {
                        enemies[i].laneOffset = -1.0f;
                    }
                }
            }

            // Обновление X позиции
            enemies[i].x = getLaneX(enemies[i].lane);
            if (enemies[i].laneOffset != 0.0f) {
                enemies[i].x = getLaneX(enemies[i].lane) * (1.0f - abs(enemies[i].laneOffset)) +
                               getLaneX(enemies[i].targetLane) * abs(enemies[i].laneOffset);
            }
        }

        // Проверка столкновения с корги
        int corgiX = getLaneX(corgiLane);
        if (laneOffset != 0.0f) {
            corgiX = (int)(getLaneX(corgiLane) * (1.0f - abs(laneOffset)) +
                           getLaneX(targetLane) * abs(laneOffset));
        }
        int corgiCurrentY = CORGI_BASE_Y + (int)corgiYOffset;

        // Хитбокс корги: фиксированный 24x50 от морды до тела
        bool collision = false;
        
        if (enemies[i].type == ENEMY_CROW) {
            // Ворона - проверка по X и Y
            if (abs((int)(enemies[i].x - corgiX)) < (CORGI_HITBOX_W / 2) &&
                abs((int)(enemies[i].y - corgiCurrentY)) < (CORGI_HITBOX_H / 2)) {
                collision = true;
            }
        } else if (enemies[i].type == ENEMY_CAT || enemies[i].type == ENEMY_DOG) {
            // Кошка и собака - проверка на той же полосе
            bool sameLane = (enemies[i].lane == corgiLane && enemies[i].laneOffset == 0.0f && laneOffset == 0.0f);
            bool transitioning = (enemies[i].lane == corgiLane || enemies[i].lane == targetLane ||
                                  enemies[i].targetLane == corgiLane || enemies[i].targetLane == targetLane);
            
            if ((sameLane || transitioning) && abs((int)(enemies[i].y - corgiCurrentY)) < (CORGI_HITBOX_H / 2)) {
                collision = true;
            }
        }
        
        if (collision) {
            enemies[i].active = false;
            takeDamage();
            applySlow(CROW_SLOW, CROW_DURATION);
        }
    }
    
    // Генерация звуковых семплов для I2S (вызывать каждый кадр)
    corgi_audio_update();
}

// ===== ОТРИСОВКА =====
void corgi_draw() {
    fb.fillSprite(COL_BLACK);

    fb.fillRect(0, GAME_TOP, SCR_W, GAME_H, fb.color565(60, 120, 60));
    fb.fillRect(ROAD_LEFT, GAME_TOP, ROAD_WIDTH, GAME_H, fb.color565(70, 70, 70));

    for (int seg = 0; seg < ROAD_SEGMENTS; seg++) {
        float t = (seg + roadOffset / 40.0f) / (float)ROAD_SEGMENTS;
        while (t >= 1.0f) t -= 1.0f;
        int y = GAME_TOP + (int)(t * GAME_H);
        for (int lane = 1; lane < NUM_LANES; lane++) {
            int laneX = ROAD_LEFT + lane * LANE_WIDTH;
            fb.fillRect(laneX - 1, y, 2, 15, COL_WHITE);
        }
    }

    fb.fillRect(ROAD_LEFT - 2, GAME_TOP, 2, GAME_H, COL_YELLOW);
    fb.fillRect(ROAD_LEFT + ROAD_WIDTH, GAME_TOP, 2, GAME_H, COL_YELLOW);

    // ── Препятствия ──
    for (int i = 0; i < MAX_OBSTACLES; i++) {
        if (!obstacles[i].active || obstacles[i].y < GAME_TOP || obstacles[i].y > GAME_BOT) continue;
        int ox = getLaneX(obstacles[i].lane);
        int oy = (int)obstacles[i].y;

        if (obstacles[i].type == OBS_BUSH) {
            drawSprite(ox - obstacle_bush_width / 2, oy - obstacle_bush_height / 2,
                      obstacle_bush, obstacle_bush_width, obstacle_bush_height);
        } else if (obstacles[i].type == OBS_CONE) {
            drawSprite(ox - obstacle_cone_width / 2, oy - obstacle_cone_height / 2,
                      obstacle_cone, obstacle_cone_width, obstacle_cone_height);
        } else {
            drawSprite(ox - obstacle_puddle_width / 2, oy - obstacle_puddle_height / 2,
                      obstacle_puddle, obstacle_puddle_width, obstacle_puddle_height);
        }
    }

    // ── Бонусы ──
    for (int i = 0; i < MAX_BONUSES; i++) {
        if (!bonuses[i].active || bonuses[i].y < GAME_TOP || bonuses[i].y > GAME_BOT) continue;
        int bx = getLaneX(bonuses[i].lane);
        int by = (int)bonuses[i].y;

        if (bonuses[i].type == BONUS_BONE) {
            drawSprite(bx - bonus_bone_width / 2, by - bonus_bone_height / 2,
                      bonus_bone, bonus_bone_width, bonus_bone_height);
        } else if (bonuses[i].type == BONUS_TOY) {
            drawSprite(bx - bonus_toy_width / 2, by - bonus_toy_height / 2,
                      bonus_toy, bonus_toy_width, bonus_toy_height);
        } else if (bonuses[i].type == BONUS_FOOD) {
            drawSprite(bx - bonus_food_width / 2, by - bonus_food_height / 2,
                      bonus_food, bonus_food_width, bonus_food_height);
        } else {
            drawSprite(bx - bonus_speedup_width / 2, by - bonus_speedup_height / 2,
                      bonus_speedup, bonus_speedup_width, bonus_speedup_height);
        }
    }

    // ── Враги (вороны и кошки) ──
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) continue;
        int ex = (int)enemies[i].x;
        int ey = (int)enemies[i].y;

        const uint16_t* enemySprite = nullptr;
        uint16_t enemyW = 0, enemyH = 0;

        if (enemies[i].type == ENEMY_CROW) {
            // Отрисовка ворон (4 кадра, 2 направления)
            if (enemies[i].leftToRight) {
                if (enemies[i].animFrame == 0) {
                    enemySprite = crow1_L; enemyW = crow1_L_width; enemyH = crow1_L_height;
                } else if (enemies[i].animFrame == 1) {
                    enemySprite = crow2_L; enemyW = crow2_L_width; enemyH = crow2_L_height;
                } else if (enemies[i].animFrame == 2) {
                    enemySprite = crow3_L; enemyW = crow3_L_width; enemyH = crow3_L_height;
                } else {
                    enemySprite = crow4_L; enemyW = crow4_L_width; enemyH = crow4_L_height;
                }
            } else {
                if (enemies[i].animFrame == 0) {
                    enemySprite = crow1_R; enemyW = crow1_R_width; enemyH = crow1_R_height;
                } else if (enemies[i].animFrame == 1) {
                    enemySprite = crow2_R; enemyW = crow2_R_width; enemyH = crow2_R_height;
                } else if (enemies[i].animFrame == 2) {
                    enemySprite = crow3_R; enemyW = crow3_R_width; enemyH = crow3_R_height;
                } else {
                    enemySprite = crow4_R; enemyW = crow4_R_width; enemyH = crow4_R_height;
                }
            }
            
        } else if (enemies[i].type == ENEMY_CAT) {
            // Отрисовка кошки (5 кадров)
            if (enemies[i].animFrame == 0) {
                enemySprite = cat1; enemyW = cat1_width; enemyH = cat1_height;
            } else if (enemies[i].animFrame == 1) {
                enemySprite = cat2; enemyW = cat2_width; enemyH = cat2_height;
            } else if (enemies[i].animFrame == 2) {
                enemySprite = cat3; enemyW = cat3_width; enemyH = cat3_height;
            } else if (enemies[i].animFrame == 3) {
                enemySprite = cat4; enemyW = cat4_width; enemyH = cat4_height;
            } else {
                enemySprite = cat5; enemyW = cat5_width; enemyH = cat5_height;
            }
            
        } else if (enemies[i].type == ENEMY_DOG) {
            // Отрисовка собаки
            if (enemies[i].dogState == DOG_STATE_BARKING) {
                // Лай (2 кадра) - левая или правая версия
                if (enemies[i].leftToRight) {
                    // Смотрит вправо
                    if (enemies[i].animFrame == 0) {
                        enemySprite = dog_bark1; enemyW = dog_bark1_width; enemyH = dog_bark1_height;
                    } else {
                        enemySprite = dog_bark2; enemyW = dog_bark2_width; enemyH = dog_bark2_height;
                    }
                } else {
                    // Смотрит влево
                    if (enemies[i].animFrame == 0) {
                        enemySprite = dog_bark1_R; enemyW = dog_bark1_R_width; enemyH = dog_bark1_R_height;
                    } else {
                        enemySprite = dog_bark2_R; enemyW = dog_bark2_R_width; enemyH = dog_bark2_R_height;
                    }
                }
            } else {
                // Прыжок (4 кадра) - левая или правая версия
                if (enemies[i].leftToRight) {
                    // Прыгает вправо
                    if (enemies[i].animFrame == 0) {
                        enemySprite = dog_jump1; enemyW = dog_jump1_width; enemyH = dog_jump1_height;
                    } else if (enemies[i].animFrame == 1) {
                        enemySprite = dog_jump2; enemyW = dog_jump2_width; enemyH = dog_jump2_height;
                    } else if (enemies[i].animFrame == 2) {
                        enemySprite = dog_jump3; enemyW = dog_jump3_width; enemyH = dog_jump3_height;
                    } else {
                        enemySprite = dog_jump4; enemyW = dog_jump4_width; enemyH = dog_jump4_height;
                    }
                } else {
                    // Прыгает влево
                    if (enemies[i].animFrame == 0) {
                        enemySprite = dog_jump1_R; enemyW = dog_jump1_R_width; enemyH = dog_jump1_R_height;
                    } else if (enemies[i].animFrame == 1) {
                        enemySprite = dog_jump2_R; enemyW = dog_jump2_R_width; enemyH = dog_jump2_R_height;
                    } else if (enemies[i].animFrame == 2) {
                        enemySprite = dog_jump3_R; enemyW = dog_jump3_R_width; enemyH = dog_jump3_R_height;
                    } else {
                        enemySprite = dog_jump4_R; enemyW = dog_jump4_R_width; enemyH = dog_jump4_R_height;
                    }
                }
            }
        }

        drawSprite(ex - enemyW / 2, ey - enemyH / 2, enemySprite, enemyW, enemyH);
    }

    // ── Корги ──
    int corgiX = getLaneX(corgiLane);
    if (laneOffset != 0.0f) {
        corgiX = (int)(getLaneX(corgiLane) * (1.0f - abs(laneOffset)) +
                       getLaneX(targetLane) * abs(laneOffset));
    }

    int corgiY = CORGI_BASE_Y + (int)corgiYOffset;  // добавляем вертикальное смещение
    const uint16_t* corgiSprite = nullptr;
    uint16_t corgiW = 0, corgiH = 0;

    if (jumpFrame > 0) {
        if (jumpFrame <= JUMP_DURATION / 2) {
            corgiSprite = corgi_jumpup;
            corgiW = corgi_jumpup_width;
            corgiH = corgi_jumpup_height;
        } else {
            corgiSprite = corgi_jumpdwn;
            corgiW = corgi_jumpdwn_width;
            corgiH = corgi_jumpdwn_height;
        }
        float t = (float)jumpFrame / (float)JUMP_DURATION;
        float jumpY = sin(t * 3.14159f) * JUMP_HEIGHT;
        corgiY -= (int)jumpY;
    } else {
        if (animFrame == 0) {
            corgiSprite = corgi_run1;
            corgiW = corgi_run1_width;
            corgiH = corgi_run1_height;
        } else if (animFrame == 1) {
            corgiSprite = corgi_run2;
            corgiW = corgi_run2_width;
            corgiH = corgi_run2_height;
        } else if (animFrame == 2) {
            corgiSprite = corgi_run3;
            corgiW = corgi_run3_width;
            corgiH = corgi_run3_height;
        } else {
            corgiSprite = corgi_run4;
            corgiW = corgi_run4_width;
            corgiH = corgi_run4_height;
        }
    }

    // Мигание при неуязвимости
    if (invulnTimer == 0 || (invulnTimer / 4) % 2 == 0) {
        drawSprite(corgiX - corgiW / 2, corgiY - corgiH, corgiSprite, corgiW, corgiH);
    }

    // ── HUD ──
    fb.fillRect(0, 0, SCR_W, HUD_TOP_H, COL_NAVY);
    fb.fillRect(0, GAME_BOT, SCR_W, HUD_BOT_H, COL_NAVY);

    int hpX = 4, hpY = 5;
    fb.drawRect(hpX, hpY, HP_BAR_WIDTH, HP_BAR_HEIGHT, COL_WHITE);
    int hpFill = (hp * HP_BAR_WIDTH) / MAX_HP;
    uint16_t hpColor = (hp == MAX_HP) ? COL_GREEN : (hp == 1) ? COL_RED : COL_YELLOW;
    fb.fillRect(hpX + 1, hpY + 1, hpFill - 2, HP_BAR_HEIGHT - 2, hpColor);

    fb.setTextSize(1);
    fb.setTextDatum(TR_DATUM);
    fb.setTextColor(COL_WHITE, COL_NAVY);
    fb.drawNumber(score, SCR_W - 4, 4);

    fb.setTextDatum(TL_DATUM);
    fb.setTextColor(COL_YELLOW, COL_NAVY);
    fb.drawString("BEST:", 4, GAME_BOT + 2);
    fb.setTextDatum(TR_DATUM);
    fb.drawNumber(hiscore, SCR_W - 4, GAME_BOT + 2);

    // Индикаторы
    fb.setTextDatum(MC_DATUM);
    if (speedupTimer > 0) {
        fb.setTextColor(COL_CYAN, COL_NAVY);
        fb.drawString("BOOST!", SCR_W / 2, 4);
    } else if (slowTimer > 0) {
        fb.setTextColor(COL_ORANGE, COL_NAVY);
        fb.drawString("SLOW", SCR_W / 2, 4);
    }

    if (nastyaMode) {
        fb.setTextDatum(TL_DATUM);
        fb.setTextColor(COL_PURPLE, COL_NAVY);
        fb.drawString("NASTYA", 4, GAME_BOT + 2);
    }

    // ── Pause Menu ──
    if (state == STATE_PAUSED) {
        fb.fillRect(15, 80, SCR_W - 30, 160, COL_BLACK);
        fb.drawRect(15, 80, SCR_W - 30, 160, COL_CYAN);

        fb.setTextSize(1);
        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(COL_CYAN, COL_BLACK);
        fb.drawString("PAUSE", SCR_W / 2, 95);

        const char* items[] = {"CONTINUE", "VOLUME", "BRIGHTNESS", "NASTYA MODE", "EXIT"};
        for (int i = 0; i < 5; i++) {
            uint16_t col = (i == pauseSelection) ? COL_YELLOW : COL_WHITE;
            fb.setTextColor(col, COL_BLACK);
            fb.drawString(items[i], SCR_W / 2, 115 + i * 20);

            if (i == 1 && pauseSelection == 1) {
                fb.drawNumber(corgi_audio_get_volume(), SCR_W / 2, 130);
            } else if (i == 2 && pauseSelection == 2) {
                fb.drawNumber(display_get_brightness(), SCR_W / 2, 150);
            } else if (i == 3) {
                fb.setTextColor(COL_LTGRAY, COL_BLACK);
                fb.drawString(nastyaMode ? "ON" : "OFF", SCR_W / 2 + 50, 175);
            }
        }
    }

    // ── Game Over ──
    if (state == STATE_GAMEOVER) {
        fb.fillRect(20, 120, SCR_W - 40, 60, COL_BLACK);
        fb.drawRect(20, 120, SCR_W - 40, 60, COL_RED);
        fb.setTextSize(2);
        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(COL_RED, COL_BLACK);
        fb.drawString("GAME", SCR_W / 2, 138);
        fb.drawString("OVER", SCR_W / 2, 156);
        fb.setTextSize(1);
        fb.setTextColor(COL_WHITE, COL_BLACK);
        fb.drawString("SW6 - EXIT", SCR_W / 2, 172);
    }

    display_flush();
}

void corgi_release() {
    Serial.println("[CORGI] Выход из игры");
}

bool corgi_finished() {
    return state == STATE_EXIT;
}