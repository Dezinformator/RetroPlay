#include <Arduino.h>
#include <math.h>
#include "sirius.h"
#include "config.h"
#include "display.h"
#include "sprites.h"
#include "joystick.h"
#include "sdcard.h"
#include "audio.h"

// ============================================================
//  sirius.cpp — логика игры SIRIUS
//  Скролл-шутер: враги летят сверху вниз волнами с HP.
//  SW1/SW4 = движение  SW2 = пауза  SW3 = лазер
//  SW5 удерживать = заряд, отпустить = импульс
// ============================================================

// ============================================================
//  СТРУКТУРЫ
// ============================================================

struct Bullet {
    float x, y, vy;
    bool  active;
};

struct Enemy {
    float  x, y;        // позиция левого верхнего угла
    float  spawnX;      // базовый X (центр покачивания)
    float  phase;       // фаза синусоиды горизонтального движения
    float  vy;          // скорость вниз (px/кадр)
    bool   alive;
    int8_t type;        // ETYPE_BOSS / BUTTERFLY / BEE
    int8_t hp;
    int8_t maxHp;
    int8_t hitFlash;    // кадров белой вспышки при попадании
    int8_t animTimer;
    int8_t animFrame;
};

struct Explosion {
    int  x, y, frame, frameTimer;
    bool active;
};

struct Star {
    float    x, y, speed;
    uint16_t color;
};

// Заряженный снаряд — летит вверх, взрывается при попадании
struct ChargeProjectile {
    bool  active;
    float x, y;          // позиция центра снаряда
    float radius;        // визуальный радиус (растёт при полёте)
    float explodeR;      // радиус взрыва при попадании
    int   damage;        // урон по области (1 или 2)
    int   explodeTimer;  // > 0 = идёт анимация взрыва
    float explodeCx, explodeCy;
};

// Лазер (SW3)
struct Laser {
    bool active;
    int  timer;
    int  x;
};

// ============================================================
//  ПАТТЕРНЫ ВОЛН
//  relX — отступ от центра волны
//  relY — смещение по Y: 0 = передний ряд (входит первым),
//         отрицательное = позади (входит позже)
// ============================================================

struct EnemySpawnDef {
    int8_t type, relX, relY;
};

struct WavePattern {
    uint8_t       count;
    EnemySpawnDef enemies[MAX_WAVE_SIZE];
};

static const WavePattern WAVE_PATTERNS[NUM_WAVE_PATTERNS] = {
    // 0: три пчелы в ряд
    { 3, { {ETYPE_BEE,-20,0},{ETYPE_BEE,0,0},{ETYPE_BEE,20,0} } },
    // 1: бабочка ведёт, две пчелы позади
    { 3, { {ETYPE_BUTTERFLY,0,0},{ETYPE_BEE,-16,-14},{ETYPE_BEE,16,-14} } },
    // 2: босс-одиночка
    { 1, { {ETYPE_BOSS,0,0} } },
    // 3: две бабочки рядом
    { 2, { {ETYPE_BUTTERFLY,-20,0},{ETYPE_BUTTERFLY,20,0} } },
    // 4: пчёлы прикрывают босса (пчёлы впереди)
    { 3, { {ETYPE_BEE,-18,0},{ETYPE_BEE,18,0},{ETYPE_BOSS,0,-16} } },
    // 5: босс ведёт, бабочки прикрывают сзади
    { 3, { {ETYPE_BOSS,0,0},{ETYPE_BUTTERFLY,-20,-14},{ETYPE_BUTTERFLY,20,-14} } },
    // 6: полная волна — пчёлы спереди, бабочки в середине, босс позади
    { 6, { {ETYPE_BEE,-28,0},{ETYPE_BEE,0,0},{ETYPE_BEE,28,0},
           {ETYPE_BUTTERFLY,-16,-14},{ETYPE_BUTTERFLY,16,-14},
           {ETYPE_BOSS,0,-28} } },
    // 7: ромб — пчёлы по углам, босс в центре-позади
    { 5, { {ETYPE_BEE,-22,0},{ETYPE_BEE,22,0},
           {ETYPE_BOSS,0,-14},
           {ETYPE_BEE,-22,-28},{ETYPE_BEE,22,-28} } },
};

// ============================================================
//  ПЕРЕМЕННЫЕ СОСТОЯНИЯ ИГРЫ
// ============================================================

static GameState state      = STATE_SPLASH;
static int       stateTimer = 0;
static int       frameCount = 0;

// --- Игрок ---
static float playerX;
static int   playerLives;
static bool  playerAlive;
static int   playerInvTimer;

// --- Лазер (SW3) ---
static Laser laser;
static bool  hasLaser;

// --- Заряд (SW1 удержание) ---
static bool              charging;
static int               chargeTimer;
static ChargeProjectile  chargeProj;

// --- Щит (SW4) ---
struct Shield {
    bool active;
    int  timer;       // SHIELD_DURATION_FRAMES → 0
    int  growTimer;   // анимация появления: SHIELD_GROW_FRAMES → 0
    bool ready;       // доступен для использования
};
static Shield shield;

// --- Враги ---
static Enemy enemies[MAX_ENEMIES];
static int   enemiesAlive;
static int   waveTimer;
static int   enemyShootTimer;

// --- Пули ---
static Bullet playerBullets[MAX_P_BULLETS];
static Bullet enemyBullets[MAX_E_BULLETS];

// --- Взрывы ---
static Explosion explosions[8];

// --- Звёзды ---
static Star stars[STAR_COUNT];

// --- Прогресс ---
static uint32_t score      = 0;
static uint32_t hiscore    = 0;
static int      stage      = 1;
static int      killCount  = 0;
static int      totalKills = 0;

// --- Настройки ---
static int  settingsVolume     = SETTINGS_VOL_DEFAULT;
static int  settingsBrightness = SETTINGS_BL_DEFAULT;
static int  settingsMenuItem   = 0;   // 0=громкость, 1=яркость
static int  settingsNavTimer   = 0;   // антидребезг навигации джойстиком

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

// Размеры и очки по типу врага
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
    // Паттерны становятся сложнее с каждым стейджем
    int maxPat = stage<=2 ? 3 : stage<=4 ? 5 : stage<=6 ? 6 : NUM_WAVE_PATTERNS;
    const WavePattern& pat = WAVE_PATTERNS[random(maxPat)];

    // Центр волны — случайный X с отступом от краёв
    int margin = 34;
    int centerX = margin + random(SCR_W - margin * 2);

    float vy = ENEMY_SPEED_BASE + (stage-1) * ENEMY_SPEED_STAGE;
    if (vy > 3.0f) vy = 3.0f;

    // Все враги волны качаются синхронно (одна начальная фаза)
    float sharedPhase = random(628) / 100.0f; // 0..2π

    for (int e = 0; e < pat.count; e++) {
        int slot = -1;
        for (int i = 0; i < MAX_ENEMIES; i++)
            if (!enemies[i].alive) { slot = i; break; }
        if (slot < 0) break;

        const EnemySpawnDef& d = pat.enemies[e];
        int t = d.type;
        int h = eH(t);

        // relY=0 → передний ряд (самый близкий к экрану)
        // relY<0 → выше (входит позже)
        enemies[slot].type      = t;
        enemies[slot].hp        = eHp(t);
        enemies[slot].maxHp     = eHp(t);
        enemies[slot].spawnX    = centerX + d.relX;
        enemies[slot].x         = enemies[slot].spawnX - eW(t)/2.0f;
        enemies[slot].y         = (float)(GAME_TOP - h) + d.relY;
        enemies[slot].phase     = sharedPhase;
        enemies[slot].vy        = vy;
        enemies[slot].alive     = true;
        enemies[slot].hitFlash  = 0;
        enemies[slot].animTimer = 0;
        enemies[slot].animFrame = 0;
        enemiesAlive++;
    }
    waveTimer = waveInterval();
}

// ============================================================
//  СМЕРТЬ ИГРОКА
// ============================================================

static void playerHit() {
    // Щит активен — блокируем урон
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

// ============================================================
//  ОБНОВЛЕНИЕ ВРАГОВ
// ============================================================

static void updateEnemies() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        Enemy& e = enemies[i];

        e.y += e.vy;
        e.phase += ENEMY_WIGGLE_SPEED;

        // X = базовая позиция + синусоидальное покачивание
        float newX = e.spawnX - eW(e.type)/2.0f + sinf(e.phase) * ENEMY_WIGGLE_AMP;
        // Ограничиваем X в рамках экрана
        int w = eW(e.type);
        if (newX < 2)            newX = 2;
        if (newX > SCR_W-w-2)    newX = SCR_W-w-2;
        e.x = newX;

        // Анимация (смена кадра каждые 12 тиков)
        if (++e.animTimer >= 12) { e.animTimer = 0; e.animFrame ^= 1; }

        // Вспышка попадания
        if (e.hitFlash > 0) e.hitFlash--;

        // Ушёл за нижний край — убираем без штрафа
        if (e.y > GAME_BOT + 10) {
            e.alive = false;
            enemiesAlive--;
        }
    }
}

// ============================================================
//  СТРЕЛЬБА ВРАГОВ
// ============================================================

static void updateEnemyShooting() {
    if (--enemyShootTimer > 0 || enemiesAlive == 0) return;

    // Стреляют только враги, уже вошедшие в игровую зону
    int  cands[MAX_ENEMIES];
    int  cnt = 0;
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
//  ЛАЗЕР (SW3)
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
        // Лазер: 1 урон за кадр, только если нет активной вспышки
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
    // Сносим пули врагов в полосе лазера
    for (int b = 0; b < MAX_E_BULLETS; b++) {
        if (enemyBullets[b].active &&
            (int)enemyBullets[b].x >= lx1 &&
            (int)enemyBullets[b].x <= lx2)
            enemyBullets[b].active = false;
    }
}

// ============================================================
//  ЩИТ (SW4) — 5 секунд неуязвимости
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
//  ЗАРЯД (SW1 удержание) — заряженный снаряд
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
                // Тап = обычная пуля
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
                // Удержание = заряженный снаряд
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

    // Движение — аналоговый джойстик (ось X)
    int ax = joystick_axis_x();
    if (ax < 0) {
        playerX -= PLAYER_SPEED;
        if (playerX < 0) playerX = 0;
    }
    if (ax > 0) {
        playerX += PLAYER_SPEED;
        if (playerX > SCR_W - PLAYER_W) playerX = SCR_W - PLAYER_W;
    }

    // SW2 = обычный огонь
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

    // SW3 = щит
    if (joystick_just_pressed(BTN_SW3) && shield.ready && !shield.active) {
        shield.active    = true;
        shield.timer     = SHIELD_DURATION_FRAMES;
        shield.growTimer = SHIELD_GROW_FRAMES;
        shield.ready     = false;
        audio_play(SFX_EXTRA_LIFE);
    }

    // SW4 = лазер
    if (joystick_just_pressed(BTN_SW4) && hasLaser && !laser.active) {
        hasLaser = false; laser.active = true;
        laser.timer = LASER_DURATION_FRAMES;
        laser.x = (int)playerX + PLAYER_W / 2;
        audio_play(SFX_BOMB);
    }

    // SW1 = заряд (удержание)
    updateCharge();
    updateShield();

    if (playerInvTimer > 0) playerInvTimer--;
}

// Взрыв заряженного снаряда — урон по области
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
    // Сносим пули врагов в радиусе взрыва
    for (int b = 0; b < MAX_E_BULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        float dx = enemyBullets[b].x - cx, dy = enemyBullets[b].y - cy;
        if (sqrtf(dx*dx + dy*dy) <= chargeProj.explodeR)
            enemyBullets[b].active = false;
    }
}

static void updateChargeProjectile() {
    if (!chargeProj.active) return;

    // Анимация взрыва после попадания
    if (chargeProj.explodeTimer > 0) {
        chargeProj.explodeTimer--;
        if (chargeProj.explodeTimer == 0) chargeProj.active = false;
        return;
    }

    // Снаряд летит вверх
    chargeProj.y -= CHARGE_PROJ_SPEED;

    // Проверяем попадание по врагам
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        float dx = (enemies[i].x + eW(enemies[i].type)/2.0f) - chargeProj.x;
        float dy = (enemies[i].y + eH(enemies[i].type)/2.0f) - chargeProj.y;
        if (sqrtf(dx*dx + dy*dy) <= chargeProj.radius + 4) {
            // Попали — взрываемся
            chargeProj.explodeCx    = chargeProj.x;
            chargeProj.explodeCy    = chargeProj.y;
            chargeProj.explodeTimer = 12;  // кадров анимации взрыва
            triggerChargeExplosion();
            spawnExplosion((int)chargeProj.x, (int)chargeProj.y);
            return;
        }
    }

    // Улетел за верхний край экрана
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

static void checkCollisions() {
    // Пули игрока → враги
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

    // Пули врагов → игрок
    for (int b = 0; b < MAX_E_BULLETS; b++) {
        if (!enemyBullets[b].active) continue;
        if (rectHit(enemyBullets[b].x, enemyBullets[b].y, 2, 6,
                    playerX, PLAYER_Y, PLAYER_W, PLAYER_H)) {
            enemyBullets[b].active = false;
            playerHit(); return;
        }
    }

    // Враг таранит игрока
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
    if (killCount >= KILLS_PER_STAGE && stage < MAX_STAGE) {
        stage++;
        killCount = 0;
        stateTimer = 65;         // ~2 сек показа "STAGE UP"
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
        // BTN_SW5 — резерв, ждёт назначения
        // if (joystick_just_pressed(BTN_SW5)) { ... }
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

        // Навигация по пунктам меню (ось X джойстика, с антидребезгом)
        if (settingsNavTimer > 0) settingsNavTimer--;
        if (settingsNavTimer == 0) {
            int nav = joystick_axis_y();
            if (nav != 0) {
                settingsMenuItem = (settingsMenuItem + nav + 2) % 2;
                settingsNavTimer = 8;  // задержка перед следующим переключением
            }

            // Изменение значения — ось Y (движение)
            int ax = joystick_axis_x();
            if (ax != 0) {
                if (settingsMenuItem == 0) {
                    // Громкость
                    settingsVolume += ax * SETTINGS_STEP;
                    settingsVolume  = constrain(settingsVolume, 0, 255);
                    audio_set_volume(settingsVolume);
                } else {
                    // Яркость
                    settingsBrightness += ax * SETTINGS_STEP;
                    settingsBrightness  = constrain(settingsBrightness, 16, 255);
                    analogWrite(PIN_BL, settingsBrightness);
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
            // 2 секунды неуязвимости — игрок успевает осмотреться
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

        // Рисуем спрайт
        switch (enemies[i].type) {
            case ETYPE_BOSS:      spr_boss(ex, ey, enemies[i].animFrame);      break;
            case ETYPE_BUTTERFLY: spr_butterfly(ex, ey, enemies[i].animFrame); break;
            case ETYPE_BEE:       spr_bee(ex, ey, enemies[i].animFrame);       break;
        }

        // Индикатор HP — маленькие точки под врагом (только если HP > 1)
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

// Светящийся шар на носу корабля при заряде SW1
static void drawChargeBuildup() {
    if (!charging || chargeTimer <= 0) return;
    float ratio = (float)chargeTimer / CHARGE_MAX_FRAMES;
    if (ratio > 1.0f) ratio = 1.0f;

    // Нос корабля — верхний центр спрайта
    int nosX = (int)playerX + PLAYER_W / 2;
    int nosY = PLAYER_Y + 2;

    // Радиус шара растёт от 1 до 6 по мере заряда
    int r = (int)(1.0f + ratio * 5.0f);

    // Пульсация на полном заряде
    bool fullCharge = (ratio >= 1.0f);
    if (fullCharge && (frameCount / 2) % 2 == 0) r += 1;

    // Три слоя — внешнее свечение, середина, яркое ядро
    if (r >= 3) fb.fillCircle(nosX, nosY, r + 2, PAL_PLAYER[3]); // тёмный ореол
    fb.fillCircle(nosX, nosY, r + 1, PAL_PLAYER[5]);              // синее свечение
    fb.fillCircle(nosX, nosY, r,     PAL_PLAYER[7]);              // светлая середина
    if (r >= 2) fb.fillCircle(nosX, nosY, r - 1, PAL_PLAYER[8]); // белое ядро
}

// Щит — энергетическая сфера вокруг корабля
static void drawShield() {
    if (!shield.active) return;

    int cx = (int)playerX + PLAYER_W / 2;
    int cy = PLAYER_Y + PLAYER_H / 2;

    // Анимация роста при появлении
    int r;
    if (shield.growTimer > 0) {
        float growRatio = 1.0f - (float)shield.growTimer / SHIELD_GROW_FRAMES;
        r = (int)(SHIELD_RADIUS * growRatio);
    } else {
        r = SHIELD_RADIUS;
    }
    if (r < 2) r = 2;

    // Последние 1.5 сек — мигает, предупреждая об истечении
    bool lowTime = shield.timer < 45;
    if (lowTime && (frameCount / 4) % 2 == 0) return;

    // Три слоя — эффект голубого свечения
    fb.drawCircle(cx, cy, r + 3, PAL_PLAYER[2]);   // тёмный внешний ореол
    fb.drawCircle(cx, cy, r + 2, PAL_PLAYER[3]);   // синий
    fb.drawCircle(cx, cy, r + 1, PAL_PLAYER[5]);   // серо-синий
    fb.drawCircle(cx, cy, r,     PAL_PLAYER[7]);   // основной светлый контур
    // Энергетические блики — 8 точек по окружности
    for (int a = 0; a < 360; a += 45) {
        float rad = a * 3.14159f / 180.0f;
        int bx = cx + (int)(r * cosf(rad));
        int by = cy + (int)(r * sinf(rad));
        fb.drawPixel(bx, by, PAL_PLAYER[8]);
    }
}

// Летящий заряженный снаряд (шар энергии)
static void drawChargeProjectile() {
    if (!chargeProj.active) return;
    int cx = (int)chargeProj.x;
    int cy = (int)chargeProj.y;
    int r  = (int)chargeProj.radius;

    if (chargeProj.explodeTimer > 0) {
        // Анимация взрыва — расширяющееся кольцо
        int er = (int)(chargeProj.explodeR * (1.0f - chargeProj.explodeTimer / 12.0f));
        fb.drawCircle(cx, cy, er + 3, PAL_PLAYER[3]);
        fb.drawCircle(cx, cy, er + 1, PAL_PLAYER[5]);
        fb.drawCircle(cx, cy, er,     PAL_PLAYER[6]);
        if (er > 3) fb.drawCircle(cx, cy, er - 2, PAL_PLAYER[8]);
    } else {
        // Летящий шар: внешнее свечение → яркое ядро
        fb.drawCircle(cx, cy, r + 2, PAL_PLAYER[3]);
        fb.drawCircle(cx, cy, r + 1, PAL_PLAYER[5]);
        fb.fillCircle(cx, cy, r,     PAL_PLAYER[6]);
        fb.fillCircle(cx, cy, r - 2, PAL_PLAYER[8]);
        // Хвост — несколько точек позади снаряда
        for (int t = 1; t <= 4; t++) {
            uint16_t tailCol = (t <= 2) ? PAL_PLAYER[6] : PAL_PLAYER[5];
            fb.drawPixel(cx,   cy + t * 3, tailCol);
            fb.drawPixel(cx+1, cy + t * 3, tailCol);
        }
    }
}

// Лазерный луч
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
    // ── Верхний HUD ──
    fb.fillRect(0, 0, SCR_W, HUD_TOP_H, COL_BLACK);
    fb.drawFastHLine(0, HUD_TOP_H-1, SCR_W, COL_DKGRAY);
    fb.setTextColor(COL_WHITE, COL_BLACK); fb.setTextSize(1);
    fb.setCursor(2, 5); fb.printf("%06lu", score);
    fb.setTextColor(COL_YELLOW, COL_BLACK);
    fb.setCursor(SCR_W/2-18, 5); fb.printf("HI%06lu", hiscore);
    fb.setTextColor(COL_CYAN, COL_BLACK);
    fb.setCursor(SCR_W-14, 5); fb.printf("S%d", stage);

    // ── Нижний HUD ──
    fb.fillRect(0, GAME_BOT, SCR_W, HUD_BOT_H, COL_BLACK);
    fb.drawFastHLine(0, GAME_BOT, SCR_W, COL_DKGRAY);

    // Жизни — крайний левый (3 иконки × 11px = 33px)
    for (int i = 0; i < playerLives; i++)
        spr_life_icon(4 + i*11, GAME_BOT+6);

    // ── Индикатор лазера — правый блок ──
    // Текст "LZR" всегда виден, иконка (луч) — только когда готов
    int lzrX = 105;
    int hudY  = GAME_BOT + 5;

    // Иконка лазера: вертикальный луч 2×7px + кружок наверху
    if (hasLaser && !laser.active) {
        fb.fillRect(lzrX, hudY, 2, 7, PAL_PLAYER[6]);
        fb.fillRect(lzrX, hudY, 2, 2, PAL_PLAYER[8]);
        fb.drawPixel(lzrX,   hudY+7, PAL_PLAYER[4]);
        fb.drawPixel(lzrX+1, hudY+7, PAL_PLAYER[4]);
    } else if (laser.active && (frameCount/3)%2==0) {
        // Мигает пока активен
        fb.fillRect(lzrX, hudY, 2, 9, PAL_PLAYER[8]);
    }
    fb.setTextColor(hasLaser ? PAL_PLAYER[6] : COL_DKGRAY, COL_BLACK);
    fb.setCursor(lzrX + 5, hudY); fb.print("LZR");

    // ── Индикатор щита — правее ──
    int sldX = 138;

    // Иконка щита: маленький круг 5px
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

    // ── Полоска заряда — по центру ──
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
    fb.setTextSize(3); fb.setTextColor(COL_YELLOW, COL_BLACK);
    fb.setCursor(18, 55); fb.print("SIRIUS");
    fb.setTextSize(1); fb.setTextColor(PAL_PLAYER[6], COL_BLACK);
    fb.setCursor(22, 100); fb.print("-- FOR ESP32 --");
    fb.setTextColor(COL_WHITE, COL_BLACK);
    fb.setCursor(20, 125); fb.printf("HI-SCORE %06lu", hiscore);
    fb.setTextColor(COL_LTGRAY, COL_BLACK);
    fb.setCursor(5, 148); fb.print("JOY  -- MOVE");
    fb.setCursor(5, 162); fb.print("SW6  -- START/PAUSE");
    fb.setCursor(5, 176); fb.print("SW2  -- FIRE");
    fb.setCursor(5, 190); fb.print("SW1  -- CHARGE SHOT");
    fb.setTextColor(PAL_PLAYER[5], COL_BLACK);
    fb.setCursor(5, 204); fb.print("HOLD SW1 = 2x POWER");
    fb.setTextColor(COL_LTGRAY, COL_BLACK);
    fb.setCursor(5, 218); fb.print("SW3  -- SHIELD (5s)");
    fb.setCursor(5, 232); fb.print("SW4  -- LASER");
    if ((frameCount/15)%2==0) {
        fb.setTextColor(COL_GREEN, COL_BLACK);
        fb.setCursor(20, 252); fb.print("PRESS SW5 TO START");
    }
    // Таблица врагов с HP
    fb.setTextColor(COL_LTGRAY, COL_BLACK);
    fb.setCursor(5, 270); fb.print("ENEMIES:");
    spr_bee(5, 282, 0);
    fb.setCursor(32, 283); fb.printf("BEE    HP:%d  %dpts", HP_BEE, SCORE_BEE);
    spr_butterfly(5, 296, 0);
    fb.setCursor(36, 297); fb.printf("MED    HP:%d  %dpts", HP_BUTTERFLY, SCORE_BUTTERFLY);
    spr_boss(5, 310, 0);
    fb.setCursor(44, 313); fb.printf("BOSS HP:%d %dpts", HP_BOSS, SCORE_BOSS);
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
    // Затемняем фон через решётку
    for (int y = GAME_TOP; y < GAME_BOT; y += 2)
        fb.drawFastHLine(0, y, SCR_W, COL_BLACK);

    // Рамка меню
    fb.drawRect(10, 95, SCR_W-20, 130, PAL_PLAYER[5]);
    fb.fillRect(11, 96, SCR_W-22, 128, COL_NAVY);

    // Заголовок
    fb.setTextSize(2); fb.setTextColor(COL_YELLOW, COL_NAVY);
    fb.setCursor(45, 104); fb.print("PAUSE");
    fb.drawFastHLine(12, 123, SCR_W-24, PAL_PLAYER[3]);

    // ── Громкость ──
    bool selVol = (settingsMenuItem == 0);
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

    // ── Яркость ──
    bool selBl = (settingsMenuItem == 1);
    fb.setTextColor(selBl ? COL_WHITE : COL_LTGRAY, COL_NAVY);
    fb.setCursor(18, 166);
    fb.print(selBl ? "> BRIGHTNESS" : "  BRIGHTNESS");
    int blBarW = (int)(80.0f * settingsBrightness / 255.0f);
    fb.fillRect(18, 177, 80, 6, COL_DKGRAY);
    fb.fillRect(18, 177, blBarW, 6, selBl ? 0xFFE0 : 0xC618);
    fb.setTextColor(PAL_PLAYER[6], COL_NAVY);
    fb.setCursor(104, 176); fb.printf("%3d%%", settingsBrightness * 100 / 255);

    // Подсказка
    fb.setTextColor(COL_DKGRAY, COL_NAVY);
    fb.setCursor(14, 200); fb.print("Y=select  X=change");
    fb.setCursor(22, 212); fb.print("SW5 = resume");
}

// ============================================================
//  ПУБЛИЧНЫЕ ФУНКЦИИ
// ============================================================

void game_init() {
    hiscore = sdcard_load_hiscore();
    score = 0; stage = 1; killCount = 0; totalKills = 0;
    playerLives = PLAYER_LIVES; frameCount = 0;
    initStars(); initPlayer(); clearEnemies(); resetBullets();
    waveTimer = 60; enemyShootTimer = ENEMY_SHOOT_BASE;
    state = STATE_SPLASH; stateTimer = 0;
    Serial.printf("[SIRIUS] Инициализирован. Рекорд: %lu\n", hiscore);
}

void game_update() {
    frameCount++;
    // Звёзды скроллятся всегда (даже на паузе — красиво)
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