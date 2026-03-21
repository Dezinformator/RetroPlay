#include <Arduino.h>
#include <math.h>
#include "sirius.h"
#include "config.h"
#include "display.h"
#include "sprites.h"
#include "joystick.h"
#include "sdcard.h"
#include "audio.h"
#include "BubbleSans.h"

// ============================================================
//  sirius.cpp — логика игры SIRIUS
//  Версия с улучшенным геймплеем + режим Nastya (god mode)
// ============================================================

// ============================================================
//  ТИПЫ ДВИЖЕНИЯ ВРАГОВ
// ============================================================
enum EnemyMove {
    MOVE_STRAIGHT,      // только вниз, без покачивания
    MOVE_SINUSOIDAL,    // падение с синусоидальным покачиванием
    MOVE_DIVE,          // пике: сначала горизонтально, потом резко вниз
    MOVE_SIDESWIPE      // заход сбоку (появляется за краем и влетает)
};

// ============================================================
//  СТРУКТУРЫ
// ============================================================

struct Bullet {
    float x, y, vy;
    bool  active;
};

struct Enemy {
    float  x, y;        // позиция левого верхнего угла
    float  spawnX;      // базовый X (центр покачивания или начальный)
    float  phase;       // фаза синусоиды горизонтального движения
    float  vy;          // скорость вниз (px/кадр)
    bool   alive;
    int8_t type;        // ETYPE_BOSS / BUTTERFLY / BEE
    int8_t hp;
    int8_t maxHp;
    int8_t hitFlash;    // кадров белой вспышки при попадании
    int8_t animTimer;
    int8_t animFrame;

    uint8_t moveType;   // тип движения (EnemyMove)
    float   divePhase;  // фаза для пике
    float   targetY;    // целевая Y для пике
};

struct Explosion {
    int  x, y, frame, frameTimer;
    bool active;
};

struct Star {
    float    x, y, speed;
    uint16_t color;
};

struct ChargeProjectile {
    bool  active;
    float x, y;
    float radius;
    float explodeR;
    int   damage;
    int   explodeTimer;
    float explodeCx, explodeCy;
};

struct Laser {
    bool active;
    int  timer;
    int  x;
};

struct Shield {
    bool active;
    int  timer;
    int  growTimer;
    bool ready;
};

// ============================================================
//  ПАТТЕРНЫ ВОЛН
// ============================================================

struct EnemySpawnDef {
    int8_t type;
    int relX, relY;
};

struct WavePattern {
    uint8_t       count;
    EnemySpawnDef enemies[MAX_WAVE_SIZE];
};

static const WavePattern WAVE_PATTERNS[NUM_WAVE_PATTERNS] = {
    { 3, { {ETYPE_BEE,-20,0},{ETYPE_BEE,0,0},{ETYPE_BEE,20,0} } },
    { 3, { {ETYPE_BUTTERFLY,0,0},{ETYPE_BEE,-16,-14},{ETYPE_BEE,16,-14} } },
    { 1, { {ETYPE_BOSS,0,0} } },
    { 2, { {ETYPE_BUTTERFLY,-20,0},{ETYPE_BUTTERFLY,20,0} } },
    { 3, { {ETYPE_BEE,-18,0},{ETYPE_BEE,18,0},{ETYPE_BOSS,0,-16} } },
    { 3, { {ETYPE_BOSS,0,0},{ETYPE_BUTTERFLY,-20,-14},{ETYPE_BUTTERFLY,20,-14} } },
    { 6, { {ETYPE_BEE,-28,0},{ETYPE_BEE,0,0},{ETYPE_BEE,28,0},
           {ETYPE_BUTTERFLY,-16,-14},{ETYPE_BUTTERFLY,16,-14},
           {ETYPE_BOSS,0,-28} } },
    { 5, { {ETYPE_BEE,-22,0},{ETYPE_BEE,22,0},
           {ETYPE_BOSS,0,-14},
           {ETYPE_BEE,-22,-28},{ETYPE_BEE,22,-28} } },
    { 4, { {ETYPE_BEE, -40, -10}, {ETYPE_BEE, -30, -20},
           {ETYPE_BEE, SCR_W+30, -10}, {ETYPE_BEE, SCR_W+20, -20} } },
    { 3, { {ETYPE_BUTTERFLY, -20, -10}, {ETYPE_BUTTERFLY, 0, -5},
           {ETYPE_BUTTERFLY, 20, -10} } },
    { 5, { {ETYPE_BOSS, 0, 0}, {ETYPE_BEE, -35, -15}, {ETYPE_BEE, 35, -15},
           {ETYPE_BEE, -45, -25}, {ETYPE_BEE, 45, -25} } },
};

// ============================================================
//  ПЕРЕМЕННЫЕ СОСТОЯНИЯ ИГРЫ
// ============================================================

static GameState state      = STATE_SPLASH;
static int       stateTimer = 0;
static int       frameCount = 0;

static float playerX;
static int   playerLives;
static bool  playerAlive;
static int   playerInvTimer;

static Laser laser;
static bool  hasLaser;

static bool              charging;
static int               chargeTimer;
static ChargeProjectile  chargeProj;

static Shield shield;

static Enemy enemies[MAX_ENEMIES];
static int   enemiesAlive;
static int   waveTimer;
static int   enemyShootTimer;

static Bullet playerBullets[MAX_P_BULLETS];
static Bullet enemyBullets[MAX_E_BULLETS];

static Explosion explosions[8];

static Star stars[STAR_COUNT];

static uint32_t score      = 0;
static uint32_t hiscore    = 0;
static int      stage      = 1;
static int      killCount  = 0;
static int      totalKills = 0;

static int  settingsVolume     = SETTINGS_VOL_DEFAULT;
static int  settingsBrightness = SETTINGS_BL_DEFAULT;
static int  settingsMenuItem   = 0;   // 0=громкость, 1=яркость, 2=Nastya Mode
static int  settingsNavTimer   = 0;

static bool nastyaMode = false;        // режим бога (неуязвимость + ускорение)

// ============================================================
//  ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ
// ============================================================

static bool rectHit(float ax, float ay, int aw, int ah,
                    float bx, float by, int bw, int bh) {
    return ax < bx+bw && ax+aw > bx && ay < by+bh && ay+ah > by;
}

static void spawnExplosion(int cx, int cy) {
    for (int i = 0; i < 8; i++) {
        if (!explosions[i].active) {
            explosions[i] = {cx, cy, 0, 4, true};
            return;
        }
    }
}

static void addScore(int pts) {
    score += pts;
    if (score > hiscore) hiscore = score;
}

static inline int eW(int t)  { return t==ETYPE_BOSS?BOSS_W:t==ETYPE_BUTTERFLY?BUTT_W:BEE_W; }
static inline int eH(int t)  { return t==ETYPE_BOSS?BOSS_H:t==ETYPE_BUTTERFLY?BUTT_H:BEE_H; }
static inline int ePts(int t){ return t==ETYPE_BOSS?SCORE_BOSS:t==ETYPE_BUTTERFLY?SCORE_BUTTERFLY:SCORE_BEE; }
static inline int eHp(int t) { return t==ETYPE_BOSS?HP_BOSS:t==ETYPE_BUTTERFLY?HP_BUTTERFLY:HP_BEE; }

// ============================================================
//  ИНИЦИАЛИЗАЦИЯ
// ============================================================

static void initStars() {
    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].x     = random(SCR_W);
        stars[i].y     = random(GAME_TOP, GAME_BOT);
        stars[i].speed = 0.3f + random(10) * 0.12f;
        stars[i].color = stars[i].speed > 1.0f ? COL_WHITE :
                         stars[i].speed > 0.6f ? COL_LTGRAY : COL_DKGRAY;
    }
}

static void initPlayer() {
    playerX              = SCR_W / 2.0f - PLAYER_W / 2.0f;
    playerAlive          = true;
    playerInvTimer       = 0;
    hasLaser             = true;
    laser.active         = false;
    laser.timer          = 0;
    charging             = false;
    chargeTimer          = 0;
    chargeProj.active    = false;
    chargeProj.explodeTimer = 0;
    shield.active        = false;
    shield.timer         = 0;
    shield.growTimer     = 0;
    shield.ready         = true;
}

static void clearEnemies() {
    for (int i = 0; i < MAX_ENEMIES; i++) enemies[i].alive = false;
    enemiesAlive = 0;
}

static void resetBullets() {
    for (int i = 0; i < MAX_P_BULLETS; i++) playerBullets[i].active = false;
    for (int i = 0; i < MAX_E_BULLETS; i++) enemyBullets[i].active  = false;
    for (int i = 0; i < 8; i++)             explosions[i].active    = false;
    laser.active         = false; laser.timer = 0;
    chargeProj.active    = false; chargeProj.explodeTimer = 0;
    charging             = false; chargeTimer = 0;
    shield.active        = false; shield.timer = 0; shield.growTimer = 0;
}

static int waveInterval() {
    int iv = WAVE_INTERVAL_BASE - (stage-1) * WAVE_INTERVAL_STAGE;
    return iv < WAVE_INTERVAL_MIN ? WAVE_INTERVAL_MIN : iv;
}

static int shootInterval() {
    int iv = ENEMY_SHOOT_BASE - (stage-1) * ENEMY_SHOOT_STAGE;
    return iv < ENEMY_SHOOT_MIN ? ENEMY_SHOOT_MIN : iv;
}

// ============================================================
//  СПАУН ВОЛНЫ
// ============================================================

static void spawnWave() {
    int maxPat = stage<=2 ? 5 : stage<=4 ? 8 : NUM_WAVE_PATTERNS;
    const WavePattern& pat = WAVE_PATTERNS[random(maxPat)];

    int centerX = SCR_W / 2;
    float baseVy = ENEMY_SPEED_BASE + (stage-1) * ENEMY_SPEED_STAGE;
    if (baseVy > 5.0f) baseVy = 5.0f;

    float sharedPhase = random(628) / 100.0f;

    for (int e = 0; e < pat.count; e++) {
        int slot = -1;
        for (int i = 0; i < MAX_ENEMIES; i++)
            if (!enemies[i].alive) { slot = i; break; }
        if (slot < 0) break;

        const EnemySpawnDef& d = pat.enemies[e];
        int t = d.type;
        int h = eH(t);

        float spawnX = centerX + d.relX;
        float spawnY = (float)(GAME_TOP - h) + d.relY;

        enemies[slot].type      = t;
        enemies[slot].hp        = eHp(t);
        enemies[slot].maxHp     = eHp(t);
        enemies[slot].spawnX    = spawnX;
        enemies[slot].x         = spawnX - eW(t)/2.0f;
        enemies[slot].y         = spawnY;
        enemies[slot].phase     = sharedPhase;

        float vy = baseVy;
        if (t == ETYPE_BEE)      vy = baseVy * ENEMY_SPEED_BEE;
        else if (t == ETYPE_BOSS) vy = baseVy * ENEMY_SPEED_BOSS;
        enemies[slot].vy        = vy;

        uint8_t moveType = MOVE_SINUSOIDAL;
        if (t == ETYPE_BEE) {
            int r = random(3);
            if (r == 0) moveType = MOVE_DIVE;
            else if (r == 1) moveType = MOVE_SIDESWIPE;
        } else if (t == ETYPE_BUTTERFLY) {
            if (random(4) == 0) moveType = MOVE_STRAIGHT;
        } else if (t == ETYPE_BOSS) {
            moveType = MOVE_SINUSOIDAL;
        }
        enemies[slot].moveType   = moveType;
        enemies[slot].divePhase  = 0.0f;
        enemies[slot].targetY    = 0.0f;

        enemies[slot].alive     = true;
        enemies[slot].hitFlash  = 0;
        enemies[slot].animTimer = 0;
        enemies[slot].animFrame = 0;
        enemiesAlive++;
    }
    waveTimer = waveInterval();
}

// ============================================================
//  ОБНОВЛЕНИЕ ВРАГОВ
// ============================================================

static void updateEnemies() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        Enemy& e = enemies[i];

        if (++e.animTimer >= 12) { e.animTimer = 0; e.animFrame ^= 1; }
        if (e.hitFlash > 0) e.hitFlash--;

        int w = eW(e.type);
        int h = eH(e.type);

        switch (e.moveType) {
            case MOVE_STRAIGHT:
                e.y += e.vy;
                break;
            case MOVE_SINUSOIDAL:
                e.y += e.vy;
                e.phase += ENEMY_WIGGLE_SPEED;
                e.x = e.spawnX - w/2.0f + sinf(e.phase) * ENEMY_WIGGLE_AMP;
                if (e.x < 2) e.x = 2;
                if (e.x > SCR_W - w - 2) e.x = SCR_W - w - 2;
                break;
            case MOVE_DIVE:
                if (e.y < GAME_TOP + 40) {
                    e.x += 1.0f;
                    if (e.x > SCR_W - w) e.x = SCR_W - w;
                    e.y += e.vy * 0.2f;
                } else {
                    e.vy *= 1.02f;
                    if (e.vy > 3.5f) e.vy = 3.5f;
                    e.y += e.vy;
                }
                break;
            case MOVE_SIDESWIPE:
                if (e.x < 0 || e.x > SCR_W - w) {
                    float targetX = (SCR_W - w) / 2.0f;
                    if (e.x < targetX) e.x += 2.0f;
                    else e.x -= 2.0f;
                } else {
                    e.y += e.vy;
                }
                break;
        }

        if (e.y > GAME_BOT) {
            e.alive = false;
            enemiesAlive--;
            continue;
        }
    }
}

// ============================================================
//  СТРЕЛЬБА ВРАГОВ
// ============================================================

static void updateEnemyShooting() {
    if (--enemyShootTimer > 0 || enemiesAlive == 0) return;

    int cands[MAX_ENEMIES];
    int cnt = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        if (enemies[i].y > GAME_TOP - 5 && enemies[i].y < GAME_BOT - 20)
            cands[cnt++] = i;
    }
    if (cnt > 0) {
        int idx = cands[random(cnt)];
        for (int b = 0; b < MAX_E_BULLETS; b++) {
            if (!enemyBullets[b].active) {
                enemyBullets[b].x      = enemies[idx].x + eW(enemies[idx].type)/2.0f - 1;
                enemyBullets[b].y      = enemies[idx].y + eH(enemies[idx].type);
                enemyBullets[b].vy     = E_BULLET_SPEED;
                enemyBullets[b].active = true;
                break;
            }
        }
    }
    enemyShootTimer = shootInterval();
}

// ============================================================
//  ЛАЗЕР
// ============================================================

static void updateLaser() {
    if (!laser.active) return;
    if (--laser.timer <= 0) { laser.active = false; return; }

    int elapsed = LASER_DURATION_FRAMES - laser.timer;
    int halfW = elapsed < 5 ? 1+elapsed : laser.timer > 5 ? LASER_WIDTH_MAX/2 : laser.timer;
    if (halfW < 1) halfW = 1;
    int lx1 = laser.x - halfW, lx2 = laser.x + halfW;

    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        if ((int)enemies[i].x + eW(enemies[i].type) < lx1) continue;
        if ((int)enemies[i].x > lx2) continue;
        if (enemies[i].hitFlash == 0) {
            enemies[i].hp--;
            enemies[i].hitFlash = 5;
            if (enemies[i].hp <= 0) {
                enemies[i].alive = false; enemiesAlive--;
                killCount++; totalKills++;
                addScore(ePts(enemies[i].type));
                spawnExplosion((int)enemies[i].x + eW(enemies[i].type)/2,
                               (int)enemies[i].y + eH(enemies[i].type)/2);
                audio_play(SFX_ENEMY_HIT);
            }
        }
    }
    for (int b = 0; b < MAX_E_BULLETS; b++) {
        if (enemyBullets[b].active &&
            (int)enemyBullets[b].x >= lx1 &&
            (int)enemyBullets[b].x <= lx2)
            enemyBullets[b].active = false;
    }
}

// ============================================================
//  ЩИТ
// ============================================================

static void updateShield() {
    if (!shield.active) return;
    if (shield.growTimer > 0) shield.growTimer--;
    if (--shield.timer <= 0) {
        shield.active = false;
        shield.timer  = 0;
    }
}

// ============================================================
//  ЗАРЯД
// ============================================================

static void updateCharge() {
    if (joystick_held(BTN_SW1)) {
        if (!chargeProj.active) {
            charging = true;
            if (chargeTimer < CHARGE_MAX_FRAMES) chargeTimer++;
        }
    } else {
        if (charging) {
            if (chargeTimer < CHARGE_TAP_FRAMES) {
                for (int b = 0; b < MAX_P_BULLETS; b++) {
                    if (!playerBullets[b].active) {
                        playerBullets[b].x      = playerX + PLAYER_W / 2.0f - 1;
                        playerBullets[b].y      = (float)PLAYER_Y - 8;
                        playerBullets[b].vy     = -P_BULLET_SPEED;
                        playerBullets[b].active = true;
                        audio_play(SFX_SHOOT);
                        break;
                    }
                }
            } else {
                float ratio    = (float)chargeTimer / CHARGE_MAX_FRAMES;
                if (ratio > 1.0f) ratio = 1.0f;
                chargeProj.active      = true;
                chargeProj.x           = playerX + PLAYER_W / 2.0f;
                chargeProj.y           = (float)PLAYER_Y - 4;
                chargeProj.radius      = CHARGE_BALL_MIN_R + ratio * (CHARGE_BALL_MAX_R - CHARGE_BALL_MIN_R);
                chargeProj.explodeR    = CHARGE_EXPLODE_MIN_R + ratio * (CHARGE_EXPLODE_MAX_R - CHARGE_EXPLODE_MIN_R);
                chargeProj.damage      = (ratio >= 1.0f) ? CHARGE_FULL_DAMAGE : CHARGE_BASE_DAMAGE;
                chargeProj.explodeTimer = 0;
                audio_play(SFX_BOMB);
            }
        }
        charging = false; chargeTimer = 0;
    }
}

// ============================================================
//  ОБНОВЛЕНИЕ ИГРОКА
// ============================================================

static void updatePlayer() {
    if (!playerAlive) return;

    float speedMult = nastyaMode ? 1.5f : 1.0f;
    float currentSpeed = PLAYER_SPEED * speedMult;

    int ax = joystick_axis_x();
    if (ax < 0) {
        playerX -= currentSpeed;
        if (playerX < 0) playerX = 0;
    }
    if (ax > 0) {
        playerX += currentSpeed;
        if (playerX > SCR_W - PLAYER_W) playerX = SCR_W - PLAYER_W;
    }

    if (joystick_just_pressed(BTN_SW2)) {
        for (int b = 0; b < MAX_P_BULLETS; b++) {
            if (!playerBullets[b].active) {
                playerBullets[b].x      = playerX + PLAYER_W / 2.0f - 1;
                playerBullets[b].y      = (float)PLAYER_Y - 8;
                playerBullets[b].vy     = -P_BULLET_SPEED;
                playerBullets[b].active = true;
                audio_play(SFX_SHOOT);
                break;
            }
        }
    }

    if (joystick_just_pressed(BTN_SW3) && shield.ready && !shield.active) {
        shield.active    = true;
        shield.timer     = SHIELD_DURATION_FRAMES;
        shield.growTimer = SHIELD_GROW_FRAMES;
        shield.ready     = false;
        audio_play(SFX_EXTRA_LIFE);
    }

    if (joystick_just_pressed(BTN_SW4) && hasLaser && !laser.active) {
        hasLaser = false; laser.active = true;
        laser.timer = LASER_DURATION_FRAMES;
        laser.x = (int)playerX + PLAYER_W / 2;
        audio_play(SFX_BOMB);
    }

    updateCharge();
    updateShield();

    if (playerInvTimer > 0) playerInvTimer--;
}

// ============================================================
//  ЗАРЯЖЕННЫЙ СНАРЯД
// ============================================================

static void triggerChargeExplosion() {
    float cx = chargeProj.explodeCx;
    float cy = chargeProj.explodeCy;

    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        float ex = enemies[i].x + eW(enemies[i].type) / 2.0f;
        float ey = enemies[i].y + eH(enemies[i].type) / 2.0f;
        float dx = ex - cx, dy = ey - cy;
        if (sqrtf(dx*dx + dy*dy) <= chargeProj.explodeR) {
            enemies[i].hp -= chargeProj.damage;
            enemies[i].hitFlash = 8;
            if (enemies[i].hp <= 0) {
                enemies[i].alive = false; enemiesAlive--;
                killCount++; totalKills++;
                addScore(ePts(enemies[i].type));
                spawnExplosion((int)ex, (int)ey);
                audio_play(SFX_ENEMY_HIT);
            }
        }
    }
    for (int b = 0; b < MAX_E_BULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        float dx = enemyBullets[b].x - cx, dy = enemyBullets[b].y - cy;
        if (sqrtf(dx*dx + dy*dy) <= chargeProj.explodeR)
            enemyBullets[b].active = false;
    }
}

static void updateChargeProjectile() {
    if (!chargeProj.active) return;

    if (chargeProj.explodeTimer > 0) {
        chargeProj.explodeTimer--;
        if (chargeProj.explodeTimer == 0) chargeProj.active = false;
        return;
    }

    chargeProj.y -= CHARGE_PROJ_SPEED;

    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        float dx = (enemies[i].x + eW(enemies[i].type)/2.0f) - chargeProj.x;
        float dy = (enemies[i].y + eH(enemies[i].type)/2.0f) - chargeProj.y;
        if (sqrtf(dx*dx + dy*dy) <= chargeProj.radius + 4) {
            chargeProj.explodeCx    = chargeProj.x;
            chargeProj.explodeCy    = chargeProj.y;
            chargeProj.explodeTimer = 12;
            triggerChargeExplosion();
            spawnExplosion((int)chargeProj.x, (int)chargeProj.y);
            return;
        }
    }

    if (chargeProj.y < GAME_TOP - chargeProj.radius) {
        chargeProj.active = false;
    }
}

// ============================================================
//  ПУЛИ
// ============================================================

static void updateBullets() {
    for (int b = 0; b < MAX_P_BULLETS; b++) {
        if (!playerBullets[b].active) continue;
        playerBullets[b].y += playerBullets[b].vy;
        if (playerBullets[b].y < GAME_TOP) playerBullets[b].active = false;
    }
    for (int b = 0; b < MAX_E_BULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        enemyBullets[b].y += enemyBullets[b].vy;
        if (enemyBullets[b].y > GAME_BOT) enemyBullets[b].active = false;
    }
}

// ============================================================
//  СТОЛКНОВЕНИЯ
// ============================================================

static void playerHit() {
    if (nastyaMode) return;                // режим бога — нет урона
    if (shield.active) return;
    if (playerInvTimer > 0) return;
    playerLives--;
    spawnExplosion((int)playerX + PLAYER_W/2, PLAYER_Y + PLAYER_H/2);
    audio_play(SFX_PLAYER_HIT);
    playerAlive = false;

    if (playerLives <= 0) {
        stateTimer = 150;
        state = STATE_GAME_OVER;
        audio_play(SFX_EXPLOSION);
        if (score >= hiscore) sdcard_save_hiscore(hiscore);
    } else {
        stateTimer = 70;
        state = STATE_PLAYER_DEAD;
        audio_play(SFX_EXPLOSION);
    }
}

static void checkCollisions() {
    for (int b = 0; b < MAX_P_BULLETS; b++) {
        if (!playerBullets[b].active) continue;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (!enemies[i].alive) continue;
            if (rectHit(playerBullets[b].x, playerBullets[b].y, 2, 8,
                        enemies[i].x, enemies[i].y, eW(enemies[i].type), eH(enemies[i].type))) {
                playerBullets[b].active = false;
                enemies[i].hp--;
                enemies[i].hitFlash = 8;
                if (enemies[i].hp <= 0) {
                    enemies[i].alive = false; enemiesAlive--;
                    killCount++; totalKills++;
                    addScore(ePts(enemies[i].type));
                    spawnExplosion((int)enemies[i].x + eW(enemies[i].type)/2,
                                   (int)enemies[i].y + eH(enemies[i].type)/2);
                    audio_play(SFX_ENEMY_HIT);
                }
                break;
            }
        }
    }

    if (!playerAlive) return;

    for (int b = 0; b < MAX_E_BULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        if (rectHit(enemyBullets[b].x, enemyBullets[b].y, 2, 6,
                    playerX, PLAYER_Y, PLAYER_W, PLAYER_H)) {
            enemyBullets[b].active = false;
            playerHit(); return;
        }
    }

    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        if (rectHit(enemies[i].x, enemies[i].y,
                    eW(enemies[i].type), eH(enemies[i].type),
                    playerX, PLAYER_Y, PLAYER_W, PLAYER_H)) {
            enemies[i].alive = false; enemiesAlive--;
            addScore(ePts(enemies[i].type));
            spawnExplosion((int)enemies[i].x + eW(enemies[i].type)/2,
                           (int)enemies[i].y + eH(enemies[i].type)/2);
            playerHit(); return;
        }
    }
}

// ============================================================
//  ПРОГРЕССИЯ
// ============================================================

static void checkStageProgress() {
    if (killCount >= KILLS_PER_STAGE) {    // убрали ограничение по MAX_STAGE
        stage++;
        killCount = 0;
        stateTimer = 65;
        state = STATE_STAGE_CLEAR;
        addScore(stage * 100);
        audio_play(SFX_STAGE_CLEAR);
    }
}

// ============================================================
//  ВЗРЫВЫ
// ============================================================

static void updateExplosions() {
    for (int i = 0; i < 8; i++) {
        if (!explosions[i].active) continue;
        if (--explosions[i].frameTimer <= 0) {
            explosions[i].frameTimer = 4;
            if (++explosions[i].frame >= 5) explosions[i].active = false;
        }
    }
}

// ============================================================
//  МАШИНА СОСТОЯНИЙ
// ============================================================

static void updateStateMachine() {
    switch (state) {

    case STATE_SPLASH:
        if (joystick_just_pressed(BTN_SW6)) {
            score = 0; stage = 1; killCount = 0; totalKills = 0;
            playerLives = PLAYER_LIVES;
            initPlayer(); clearEnemies(); resetBullets();
            waveTimer = 30;
            enemyShootTimer = ENEMY_SHOOT_BASE;
            state = STATE_PLAYING;
        }
        break;

    case STATE_PLAYING:
        if (joystick_just_pressed(BTN_SW6)) { state = STATE_PAUSED; break; }
        updateEnemies();
        updateEnemyShooting();
        updatePlayer();
        updateLaser();
        updateChargeProjectile();
        updateBullets();
        checkCollisions();
        checkStageProgress();
        if (--waveTimer <= 0) spawnWave();
        break;

    case STATE_PAUSED:
        if (joystick_just_pressed(BTN_SW6)) { state = STATE_PLAYING; break; }

        if (settingsNavTimer > 0) settingsNavTimer--;
        if (settingsNavTimer == 0) {
            int nav = joystick_axis_y();
            if (nav != 0) {
                settingsMenuItem = (settingsMenuItem + nav + 3) % 3;   // теперь 3 пункта
                settingsNavTimer = 8;
            }

            int ax = joystick_axis_x();
            if (ax != 0) {
                if (settingsMenuItem == 0) {
                    settingsVolume += ax * SETTINGS_STEP;
                    settingsVolume  = constrain(settingsVolume, 0, 255);
                    audio_set_volume(settingsVolume);
                } else if (settingsMenuItem == 1) {
                    settingsBrightness += ax * SETTINGS_STEP;
                    settingsBrightness  = constrain(settingsBrightness, 16, 255);
                    analogWrite(PIN_BL, settingsBrightness);
                } else if (settingsMenuItem == 2) {
                    // Переключение Nastya Mode при любом движении вбок
                    if (ax != 0) {
                        nastyaMode = !nastyaMode;
                        settingsNavTimer = 12;  // небольшая задержка, чтобы не переключалось много раз
                    }
                }
                settingsNavTimer = 6;
            }
        }
        break;

    case STATE_PLAYER_DEAD:
        updateEnemies(); updateBullets(); updateExplosions();
        if (--waveTimer <= 0) spawnWave();
        if (--stateTimer <= 0) {
            initPlayer(); playerInvTimer = PLAYER_INV_FRAMES;
            hasLaser = true; shield.ready = true;
            resetBullets();
            enemyShootTimer = shootInterval();
            state = STATE_PLAYING;
        }
        break;

    case STATE_STAGE_CLEAR:
        updateEnemies(); updateBullets(); updateExplosions();
        if (--waveTimer <= 0) spawnWave();
        if (--stateTimer <= 0) {
            hasLaser = true; shield.ready = true;
            resetBullets();
            playerInvTimer = 60;
            state = STATE_PLAYING;
        }
        break;

    case STATE_GAME_OVER:
        if (--stateTimer <= 0) state = STATE_SPLASH;
        if (joystick_just_pressed(BTN_SW6)) state = STATE_SPLASH;
        break;
    }
}

// ============================================================
//  РИСОВАНИЕ
// ============================================================

static void drawStars() {
    for (int i = 0; i < STAR_COUNT; i++)
        spr_star((int)stars[i].x, (int)stars[i].y, stars[i].color);
}

static void drawEnemies() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        int ex = (int)enemies[i].x;
        int ey = (int)enemies[i].y;
        int w  = eW(enemies[i].type);
        int h  = eH(enemies[i].type);

        switch (enemies[i].type) {
            case ETYPE_BOSS:      spr_boss(ex, ey, enemies[i].animFrame);      break;
            case ETYPE_BUTTERFLY: spr_butterfly(ex, ey, enemies[i].animFrame); break;
            case ETYPE_BEE:       spr_bee(ex, ey, enemies[i].animFrame);       break;
        }

        if (enemies[i].maxHp > 1) {
            int dotX = ex + (w - enemies[i].maxHp * 4) / 2;
            int dotY = ey + h + 2;
            for (int d = 0; d < enemies[i].maxHp; d++) {
                uint16_t col = (d < enemies[i].hp) ? PAL_PLAYER[6] : COL_DKGRAY;
                fb.fillRect(dotX + d*4, dotY, 3, 2, col);
            }
        }
    }
}

static void drawBullets() {
    for (int b = 0; b < MAX_P_BULLETS; b++)
        if (playerBullets[b].active)
            spr_player_bullet((int)playerBullets[b].x, (int)playerBullets[b].y);
    for (int b = 0; b < MAX_E_BULLETS; b++)
        if (enemyBullets[b].active)
            spr_enemy_bullet((int)enemyBullets[b].x, (int)enemyBullets[b].y);
}

static void drawExplosions() {
    for (int i = 0; i < 8; i++)
        if (explosions[i].active)
            spr_explosion(explosions[i].x, explosions[i].y, explosions[i].frame);
}

static void drawChargeBuildup() {
    if (!charging || chargeTimer <= 0) return;
    float ratio = (float)chargeTimer / CHARGE_MAX_FRAMES;
    if (ratio > 1.0f) ratio = 1.0f;
    int nosX = (int)playerX + PLAYER_W / 2;
    int nosY = PLAYER_Y + 2;
    int r = (int)(1.0f + ratio * 5.0f);
    bool fullCharge = (ratio >= 1.0f);
    if (fullCharge && (frameCount / 2) % 2 == 0) r += 1;
    if (r >= 3) fb.fillCircle(nosX, nosY, r + 2, PAL_PLAYER[3]);
    fb.fillCircle(nosX, nosY, r + 1, PAL_PLAYER[5]);
    fb.fillCircle(nosX, nosY, r,     PAL_PLAYER[7]);
    if (r >= 2) fb.fillCircle(nosX, nosY, r - 1, PAL_PLAYER[8]);
}

static void drawShield() {
    if (!shield.active) return;
    int cx = (int)playerX + PLAYER_W / 2;
    int cy = PLAYER_Y + PLAYER_H / 2;
    int r;
    if (shield.growTimer > 0) {
        float growRatio = 1.0f - (float)shield.growTimer / SHIELD_GROW_FRAMES;
        r = (int)(SHIELD_RADIUS * growRatio);
    } else {
        r = SHIELD_RADIUS;
    }
    if (r < 2) r = 2;
    bool lowTime = shield.timer < 45;
    if (lowTime && (frameCount / 4) % 2 == 0) return;
    fb.drawCircle(cx, cy, r + 3, PAL_PLAYER[2]);
    fb.drawCircle(cx, cy, r + 2, PAL_PLAYER[3]);
    fb.drawCircle(cx, cy, r + 1, PAL_PLAYER[5]);
    fb.drawCircle(cx, cy, r,     PAL_PLAYER[7]);
    for (int a = 0; a < 360; a += 45) {
        float rad = a * 3.14159f / 180.0f;
        int bx = cx + (int)(r * cosf(rad));
        int by = cy + (int)(r * sinf(rad));
        fb.drawPixel(bx, by, PAL_PLAYER[8]);
    }
}

static void drawChargeProjectile() {
    if (!chargeProj.active) return;
    int cx = (int)chargeProj.x;
    int cy = (int)chargeProj.y;
    int r  = (int)chargeProj.radius;
    if (chargeProj.explodeTimer > 0) {
        int er = (int)(chargeProj.explodeR * (1.0f - chargeProj.explodeTimer / 12.0f));
        fb.drawCircle(cx, cy, er + 3, PAL_PLAYER[3]);
        fb.drawCircle(cx, cy, er + 1, PAL_PLAYER[5]);
        fb.drawCircle(cx, cy, er,     PAL_PLAYER[6]);
        if (er > 3) fb.drawCircle(cx, cy, er - 2, PAL_PLAYER[8]);
    } else {
        fb.drawCircle(cx, cy, r + 2, PAL_PLAYER[3]);
        fb.drawCircle(cx, cy, r + 1, PAL_PLAYER[5]);
        fb.fillCircle(cx, cy, r,     PAL_PLAYER[6]);
        fb.fillCircle(cx, cy, r - 2, PAL_PLAYER[8]);
        for (int t = 1; t <= 4; t++) {
            uint16_t tailCol = (t <= 2) ? PAL_PLAYER[6] : PAL_PLAYER[5];
            fb.drawPixel(cx,   cy + t * 3, tailCol);
            fb.drawPixel(cx+1, cy + t * 3, tailCol);
        }
    }
}

static void drawLaser() {
    if (!laser.active) return;
    int elapsed = LASER_DURATION_FRAMES - laser.timer;
    int halfW = elapsed < 5 ? 1+elapsed : laser.timer > 5 ? LASER_WIDTH_MAX/2 : laser.timer;
    if (halfW < 1) halfW = 1;
    int lx = laser.x, y1 = GAME_TOP, y2 = PLAYER_Y;
    uint16_t outerColor = laser.timer > 5 ? 0x033F : 0x0115;
    if (halfW >= 3) {
        fb.drawFastVLine(lx-halfW, y1, y2-y1, outerColor);
        fb.drawFastVLine(lx+halfW, y1, y2-y1, outerColor);
    }
    if (halfW >= 2)
        fb.fillRect(lx-halfW+1, y1, halfW*2-1, y2-y1, PAL_PLAYER[5]);
    fb.drawFastVLine(lx,   y1, y2-y1, PAL_PLAYER[8]);
    fb.drawFastVLine(lx+1, y1, y2-y1, PAL_PLAYER[8]);
    int fr = halfW+2;
    fb.fillCircle(lx, PLAYER_Y, fr,   PAL_PLAYER[5]);
    fb.fillCircle(lx, PLAYER_Y, fr/2, PAL_PLAYER[8]);
}

static void drawHUD() {
    fb.fillRect(0, 0, SCR_W, HUD_TOP_H, COL_BLACK);
    fb.drawFastHLine(0, HUD_TOP_H-1, SCR_W, COL_DKGRAY);
    fb.setTextColor(COL_WHITE, COL_BLACK); fb.setTextSize(1);
    fb.setCursor(2, 5); fb.printf("%06lu", score);
    fb.setTextColor(COL_YELLOW, COL_BLACK);
    fb.setCursor(SCR_W/2-18, 5); fb.printf("HI%06lu", hiscore);
    fb.setTextColor(COL_CYAN, COL_BLACK);
    fb.setCursor(SCR_W-14, 5); fb.printf("S%d", stage);

    fb.fillRect(0, GAME_BOT, SCR_W, HUD_BOT_H, COL_BLACK);
    fb.drawFastHLine(0, GAME_BOT, SCR_W, COL_DKGRAY);

    for (int i = 0; i < playerLives; i++)
        spr_life_icon(4 + i*11, GAME_BOT+6);

    int lzrX = 105;
    int hudY  = GAME_BOT + 5;

    if (hasLaser && !laser.active) {
        fb.fillRect(lzrX, hudY, 2, 7, PAL_PLAYER[6]);
        fb.fillRect(lzrX, hudY, 2, 2, PAL_PLAYER[8]);
        fb.drawPixel(lzrX,   hudY+7, PAL_PLAYER[4]);
        fb.drawPixel(lzrX+1, hudY+7, PAL_PLAYER[4]);
    } else if (laser.active && (frameCount/3)%2==0) {
        fb.fillRect(lzrX, hudY, 2, 9, PAL_PLAYER[8]);
    }
    fb.setTextColor(hasLaser ? PAL_PLAYER[6] : COL_DKGRAY, COL_BLACK);
    fb.setCursor(lzrX + 5, hudY); fb.print("LZR");

    int sldX = 138;
    if (shield.active) {
        bool lowTime = shield.timer < 45;
        uint16_t shC = lowTime ? ((frameCount/4)%2==0 ? PAL_PLAYER[7] : COL_DKGRAY)
                                : PAL_PLAYER[6];
        fb.drawCircle(sldX+2, hudY+4, 4, shC);
        fb.drawCircle(sldX+2, hudY+4, 3, PAL_PLAYER[4]);
    } else if (shield.ready) {
        fb.drawCircle(sldX+2, hudY+4, 4, PAL_PLAYER[4]);
        fb.drawCircle(sldX+2, hudY+4, 2, PAL_PLAYER[6]);
        fb.drawPixel(sldX+2,  hudY+4,    PAL_PLAYER[8]);
    }
    uint16_t sldTextC = shield.active ? PAL_PLAYER[7] :
                        shield.ready  ? PAL_PLAYER[6] : COL_DKGRAY;
    fb.setTextColor(sldTextC, COL_BLACK);
    fb.setCursor(sldX + 7, hudY); fb.print("SLD");

    if (charging && chargeTimer > 0) {
        float ratio = (float)chargeTimer / CHARGE_MAX_FRAMES;
        if (ratio > 1.0f) ratio = 1.0f;
        int barW = (int)(44.0f * ratio);
        int barX = (SCR_W-44)/2, barY = GAME_BOT+7;
        fb.fillRect(barX, barY, 44, 4, COL_DKGRAY);
        uint16_t barC = ratio>=1.0f ? PAL_PLAYER[8] :
                        ratio>=0.6f ? PAL_PLAYER[7] : PAL_PLAYER[6];
        fb.fillRect(barX, barY, barW, 4, barC);
        if (ratio >= 1.0f && (frameCount/5)%2==0)
            fb.drawRect(barX-1, barY-1, 46, 6, PAL_PLAYER[8]);
    }
}

static void drawSplash() {
    fb.fillSprite(COL_BLACK);
    drawStars();

    fb.loadFont(BubbleSans);
    fb.setTextDatum(TL_DATUM);

    fb.setTextColor(COL_YELLOW, COL_BLACK);
    fb.drawString("СИРИУС", 18, 55);

    fb.setTextColor(PAL_PLAYER[6], COL_BLACK);
    fb.drawString("– ДЛЯ ESP32 –", 30, 100);

    fb.setTextColor(COL_WHITE, COL_BLACK);
    char buf[64];
    sprintf(buf, "РЕКОРД   %06lu", hiscore);
    fb.drawString(buf, 20, 125);

    fb.setTextColor(COL_LTGRAY, COL_BLACK);
    fb.drawString("СТИК – ДВИЖЕНИЕ", 5, 148);
    fb.drawString("SW6 – СТАРТ/ПАУЗА", 5, 162);
    fb.drawString("SW2 – ОГОНЬ", 5, 176);
    fb.drawString("SW1 – ЗАРЯД (УДЕРЖИВАЙ)", 5, 190);
    fb.drawString("SW3 – ЩИТ (5с)", 5, 204);
    fb.drawString("SW4 – ЛАЗЕР", 5, 218);

    if ((frameCount / 15) % 2 == 0) {
        fb.setTextColor(COL_YELLOW, COL_BLACK);
        fb.drawString("НАЖМИ SW5 ДЛЯ СТАРТА", 10, 252);
    }

    fb.setTextColor(COL_LTGRAY, COL_BLACK);
    fb.drawString("ВРАГИ:", 5, 270);

    spr_bee(5, 282, 0);
    sprintf(buf, "СТИНГЕР: ХП %d  %d pts", HP_BEE, SCORE_BEE);
    fb.drawString(buf, 40, 283);

    spr_butterfly(5, 296, 0);
    sprintf(buf, "КРЭШЕР: ХП %d  %d pts", HP_BUTTERFLY, SCORE_BUTTERFLY);
    fb.drawString(buf, 40, 297);

    spr_boss(5, 305, 0);
    sprintf(buf, "ХЕЙВИ: ХП %d %d pts", HP_BOSS, SCORE_BOSS);
    fb.drawString(buf, 40, 310);

    fb.unloadFont();
}

static void drawGameOver() {
    fb.fillSprite(COL_BLACK);
    drawStars(); drawExplosions();
    fb.setTextSize(3); fb.setTextColor(COL_RED, COL_BLACK);
    fb.setCursor(18, 100); fb.print("GAME");
    fb.setCursor(18, 135); fb.print("OVER");
    fb.setTextSize(1); fb.setTextColor(COL_WHITE, COL_BLACK);
    fb.setCursor(10, 185); fb.printf("SCORE   %06lu", score);
    fb.setCursor(10, 201); fb.printf("HI-BEST %06lu", hiscore);
    fb.setCursor(10, 217); fb.printf("KILLS   %d", totalKills);
    fb.setCursor(10, 233); fb.printf("STAGE   %d", stage);
    if (score >= hiscore && score > 0 && (frameCount/10)%2==0) {
        fb.setTextColor(COL_YELLOW, COL_BLACK);
        fb.setCursor(20, 258); fb.print("** NEW RECORD! **");
    }
    if ((frameCount/20)%2==0) {
        fb.setTextColor(COL_LTGRAY, COL_BLACK);
        fb.setCursor(20, 278); fb.print("PRESS ANY BUTTON");
    }
}

static void drawStageClear() {
    fb.fillRect(10, 125, SCR_W-20, 50, COL_NAVY);
    fb.drawRect(10, 125, SCR_W-20, 50, PAL_PLAYER[6]);
    fb.setTextSize(2); fb.setTextColor(COL_YELLOW, COL_NAVY);
    fb.setCursor(18, 135); fb.print("STAGE UP!");
    fb.setTextSize(1); fb.setTextColor(PAL_PLAYER[6], COL_NAVY);
    fb.setCursor(25, 158); fb.printf("STAGE %d  +%d PTS", stage, stage*100);
}

static void drawPause() {
    for (int y = GAME_TOP; y < GAME_BOT; y += 2)
        fb.drawFastHLine(0, y, SCR_W, COL_BLACK);

    fb.drawRect(10, 95, SCR_W-20, 130, PAL_PLAYER[5]);
    fb.fillRect(11, 96, SCR_W-22, 128, COL_NAVY);

    fb.setTextSize(2); fb.setTextColor(COL_YELLOW, COL_NAVY);
    fb.setCursor(45, 104); fb.print("PAUSE");
    fb.drawFastHLine(12, 123, SCR_W-24, PAL_PLAYER[3]);

    bool selVol = (settingsMenuItem == 0);
    bool selBl  = (settingsMenuItem == 1);
    bool selNst = (settingsMenuItem == 2);

    fb.setTextSize(1);
    fb.setTextColor(selVol ? COL_WHITE : COL_LTGRAY, COL_NAVY);
    fb.setCursor(18, 132);
    fb.print(selVol ? "> VOLUME" : "  VOLUME");
    int volBarW = (int)(80.0f * settingsVolume / 255.0f);
    fb.fillRect(18, 143, 80, 6, COL_DKGRAY);
    fb.fillRect(18, 143, volBarW, 6, selVol ? PAL_PLAYER[7] : PAL_PLAYER[4]);
    fb.setTextColor(PAL_PLAYER[6], COL_NAVY);
    fb.setCursor(104, 142); fb.printf("%3d%%", settingsVolume * 100 / 255);

    fb.drawFastHLine(12, 158, SCR_W-24, PAL_PLAYER[2]);

    fb.setTextColor(selBl ? COL_WHITE : COL_LTGRAY, COL_NAVY);
    fb.setCursor(18, 166);
    fb.print(selBl ? "> BRIGHTNESS" : "  BRIGHTNESS");
    int blBarW = (int)(80.0f * settingsBrightness / 255.0f);
    fb.fillRect(18, 177, 80, 6, COL_DKGRAY);
    fb.fillRect(18, 177, blBarW, 6, selBl ? 0xFFE0 : 0xC618);
    fb.setTextColor(PAL_PLAYER[6], COL_NAVY);
    fb.setCursor(104, 176); fb.printf("%3d%%", settingsBrightness * 100 / 255);

    fb.drawFastHLine(12, 192, SCR_W-24, PAL_PLAYER[2]);

    // Третий пункт – Nastya Mode
    fb.setTextColor(selNst ? COL_WHITE : COL_LTGRAY, COL_NAVY);
    fb.setCursor(18, 200);
    fb.print(selNst ? "> NASTYA MODE" : "  NASTYA MODE");
    fb.setTextColor(PAL_PLAYER[6], COL_NAVY);
    fb.setCursor(110, 200);
    fb.print(nastyaMode ? "ON " : "OFF");

    fb.setTextColor(COL_DKGRAY, COL_NAVY);
    fb.setCursor(14, 220); fb.print("Y=select  X=change");
    fb.setCursor(22, 232); fb.print("SW5 = resume");
}

// ============================================================
//  ПУБЛИЧНЫЕ ФУНКЦИИ
// ============================================================

void game_init() {
    hiscore = sdcard_load_hiscore();
    score = 0; stage = 1; killCount = 0; totalKills = 0;
    playerLives = PLAYER_LIVES; frameCount = 0;
    nastyaMode = false;                    // по умолчанию выключен
    initStars(); initPlayer(); clearEnemies(); resetBullets();
    waveTimer = 60; enemyShootTimer = ENEMY_SHOOT_BASE;
    state = STATE_SPLASH; stateTimer = 0;
    Serial.printf("[SIRIUS] Инициализирован. Рекорд: %lu\n", hiscore);
}

void game_update() {
    frameCount++;
    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].y += stars[i].speed;
        if (stars[i].y >= GAME_BOT) {
            stars[i].y = GAME_TOP; stars[i].x = random(SCR_W);
        }
    }
    updateExplosions();
    updateStateMachine();
    audio_update();
}

void game_draw() {
    fb.fillSprite(COL_BLACK);
    switch (state) {
    case STATE_SPLASH:
        drawSplash(); break;
    case STATE_PLAYING:
    case STATE_PLAYER_DEAD:
        drawStars(); drawEnemies(); drawBullets();
        drawLaser(); drawChargeProjectile(); drawExplosions();
        drawChargeBuildup();
        drawShield();
        if (playerAlive)
            spr_player((int)playerX, PLAYER_Y, playerInvTimer > 0, frameCount);
        drawHUD(); break;
    case STATE_PAUSED:
        drawStars(); drawEnemies(); drawBullets();
        if (playerAlive) spr_player((int)playerX, PLAYER_Y, false, frameCount);
        drawHUD(); drawPause(); break;
    case STATE_STAGE_CLEAR:
        drawStars(); drawEnemies(); drawBullets(); drawExplosions();
        if (playerAlive) spr_player((int)playerX, PLAYER_Y, false, frameCount);
        drawHUD(); drawStageClear(); break;
    case STATE_GAME_OVER:
        drawGameOver(); break;
    }
}