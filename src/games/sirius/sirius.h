#pragma once
#include <Arduino.h>
#include "sirius_config.h"

enum GameState {
    STATE_PLAYING, STATE_PAUSED,
    STATE_PLAYER_DEAD, STATE_STAGE_CLEAR, STATE_GAME_OVER
};

enum StingerState { STING_HOLDING, STING_DIVING, STING_RETURNING };

struct Enemy {
    bool    active;
    uint8_t type;
    float   x, y;
    int8_t  hp;
    int8_t  hitFlash;
    float   speedY, stepX, angle;
    float   targetX, targetY;
    uint8_t shootTimer, shootInterval;
    StingerState stingState;
    uint8_t formIdx, formGroup, holdTimer;
};

// Снаряд игрока — обычная пуля или crossed
struct PlayerBullet {
    bool    active;
    float   x, y, vx, vy;
    uint8_t frame;      // кадр анимации (для crossed)
    bool    isCrossed;  // тип: false=обычная, true=crossed
};

struct EnemyBullet {
    bool active; float x,y,vx,vy; uint8_t type;
};

struct Explosion {
    bool active; float x,y; uint8_t frame, size, timer;
};

struct Powerup {
    bool active; uint8_t type; float x,y;
};

struct ActiveEffects {
    // Оружейные бонусы (до конца уровня/смерти)
    bool    has3way;
    bool    hasLaser;
    bool    hasCrossed;
    // Утилитарные (до конца уровня/смерти)
    bool    hasRapid;
    bool    hasShield;
    // Временные
    int16_t timerBonusPts;
    int16_t timerSpeedup;
    // Бомбы
    uint8_t bombs;
    // Таймеры лазера
    uint8_t laserCooldown;
    uint8_t laserTickTimer;
    uint8_t laserTickCount;
    uint8_t laserFrame;     // кадр анимации лазера (0..4)
    uint8_t laserAnimTimer; // таймер смены кадра
    // Автострельба
    uint8_t autoFireTimer;
    // Чередование пуль (shotG/shotB)
    bool    shotToggle;
};

struct Player {
    float x; int16_t y;
    int8_t lives;
    uint32_t score, hiScore;
    int16_t invTimer;
};

extern Player         player;
extern Enemy          enemies[MAX_ENEMIES];
extern PlayerBullet   pBullets[MAX_P_BULLETS];
extern EnemyBullet    eBullets[MAX_E_BULLETS];
extern Explosion      explosions[MAX_EXPLOSIONS];
extern Powerup        powerups[MAX_POWERUPS];
extern ActiveEffects  fx;
extern GameState      gameState;
extern int            frameCount;
extern bool           nastyaMode;

void game_init();
void game_update();
void game_draw();
bool game_wants_menu();  // true когда игрок нажал SW5 на паузе → выход в главное меню

void enemy_spawn_strider(float x, float y, float speedY, uint8_t shootInterval);
void enemy_spawn_stinger_group(float* xs, uint8_t count, uint8_t groupId);
void enemy_spawn_octopus(float x, float y);

void spawn_explosion(float x, float y, uint8_t size);
void spawn_powerup_at(float x, float y, uint8_t type);
void fire_player_bullet(float x, float y, float vx, float vy);
void fire_crossed(float x, float y);
void enemy_bullet_fire(float x, float y, float vx, float vy, uint8_t type);
bool aabb_hit(float ax,float ay,uint8_t aw,uint8_t ah,float bx,float by,uint8_t bw,uint8_t bh);
void player_take_hit();
void level_complete();
