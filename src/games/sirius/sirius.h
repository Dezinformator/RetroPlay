#pragma once
#include <Arduino.h>
#include "config.h"

// ============================================================
//  sirius.h — структуры данных и интерфейс игровой логики
//
//  sirius.cpp содержит ТОЛЬКО общую механику:
//    движение игрока, пули, коллизии пуль↔враги, HUD, паузу.
//
//  Всё специфичное для уровня 1 (волны, босс, коллизии босса)
//  находится в level1.cpp.
// ============================================================

// ===== СОСТОЯНИЯ ИГРЫ =====
enum GameState {
    STATE_PLAYING,
    STATE_PAUSED,
    STATE_PLAYER_DEAD,
    STATE_STAGE_CLEAR,
    STATE_GAME_OVER
};

// ===== ПАТТЕРНЫ ДВИЖЕНИЯ =====
enum EnemyPattern {
    PAT_A_DIVE      = 0,
    PAT_B_HLINE     = 1,
    PAT_C_ZIGZAG    = 2,
    PAT_D_SNAKE     = 3,
    PAT_E_KAMIKAZE  = 4,
    PAT_BOSS        = 5
};

// ===== ВРАГ =====
struct Enemy {
    bool    active;
    uint8_t type;
    float   x, y;
    int8_t  hp;
    int8_t  hitFlash;
    uint8_t pattern;
    float   speedX, speedY;
    float   stepX;
    float   angle;
    uint8_t shootTimer;
    uint8_t shootInterval;
    bool    formationMode;
    uint8_t formationIdx;
    uint8_t snakeIdx;
    bool    kamikazeActive;
    float   formOffsetX;
};

// ===== ПУЛЯ =====
struct Bullet {
    bool    active;
    float   x, y;
    float   vx, vy;
    uint8_t type;      // 0=игрок, 1=враг, 2=энерг.голубая, 3=boss_fan
    uint8_t damage;
};

// ===== ЗАРЯЖЕННЫЙ СНАРЯД =====
struct ChargeBall {
    bool    active;
    float   x, y;
    uint8_t radius;
    uint8_t power;
};

// ===== ВЗРЫВ =====
struct Explosion {
    bool    active;
    float   x, y;
    uint8_t frame;
    uint8_t size;      // 0=S(16x15), 1=M(32x30), 2=L(64x60)
    uint8_t timer;     // кадров до смены фрейма
};

// ===== ИГРОК =====
struct Player {
    float    x;
    int16_t  y;
    int8_t   lives;
    uint32_t score;
    uint32_t hiScore;
    int16_t  invTimer;
    bool     shieldActive;
    int16_t  shieldTimer;
    int16_t  laserTimer;
    uint8_t  chargeFrames;
    bool     chargeFiring;
    ChargeBall chargeBall;
};

// ===== ФОРМАЦИЯ (Heavy) =====
struct Formation {
    bool    active;
    float   leaderX;
    float   targetX;
    uint8_t count;
    bool    broken;
};

// ===== ГЛОБАЛЬНЫЕ ОБЪЕКТЫ =====
extern Player    player;
extern Enemy     enemies[MAX_ENEMIES];
extern Bullet    pBullets[MAX_P_BULLETS];
extern Bullet    eBullets[MAX_E_BULLETS];
extern Explosion explosions[MAX_EXPLOSIONS];
extern Formation formation;
extern GameState gameState;
extern int       frameCount;
extern bool      nastyaMode;

// ===== ОСНОВНОЙ ИНТЕРФЕЙС =====
void game_init();
void game_update();
void game_draw();

// ===== ВСПОМОГАТЕЛЬНЫЕ (используются из level1.cpp) =====
void enemy_spawn(uint8_t type, uint8_t pattern,
                 float x, float y,
                 float speedX, float speedY,
                 uint8_t shootInterval,
                 float formOffsetX = 0.0f);

void spawn_explosion(float x, float y, uint8_t size);
void player_bullet_fire(float x, float y);
void enemy_bullet_fire(float x, float y, float vx, float vy, uint8_t type);

bool aabb_hit(float ax, float ay, uint8_t aw, uint8_t ah,
              float bx, float by, uint8_t bw, uint8_t bh);

// Нанести урон игроку (вызывается из level1.cpp когда босс попадает)
void player_take_hit();

// Сигнал завершения уровня (вызывается из level1.cpp)
void level_complete();
