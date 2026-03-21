#include "level1.h"
#include "sirius.h"
#include "sprites.h"
#include "display.h"
#include "config.h"
#include "audio.h"
#include <math.h>

// ============================================================
//  level1.cpp — скрипт уровня 1 + ВСЯ логика босса
//
//  Структура:
//    Волны 1-4: рядовые враги (фреймы 60-1350)
//    Босс     : фреймы 1400+ (фаза1 → фаза2 → фаза3)
//
//  Фаза 2 отображает P2-спрайт (крылья) поверх P3-спрайта.
//  После уничтожения обеих пушек — крылья исчезают,
//  остаётся P3 с лазером.
// ============================================================

// ============================================================
//  СОСТОЯНИЕ БОССА
// ============================================================
enum BossPhase {
    BOSS_NONE    = 0,
    BOSS_ENTER   = 1,   // въезжает сверху
    BOSS_PHASE1  = 2,   // кабина + носовые пушки
    BOSS_P1_DYING= 3,   // взрывы по кабине
    BOSS_PHASE2  = 4,   // крылья с пушками (P2 + P3 вместе)
    BOSS_P2_DYING= 5,   // пушки взрываются
    BOSS_PHASE3  = 6,   // только P3 — лазерное ядро
    BOSS_DEAD    = 7
};

static struct BossState {
    bool      active;
    BossPhase phase;
    float     x, y;
    float     targetY;

    // Фаза 1
    int16_t   p1Hp;
    uint8_t   p1ShootSide;
    uint8_t   p1ShootTimer;

    // Фаза 2
    int16_t   p2HpL, p2HpR;
    bool      p2LDead, p2RDead;
    uint8_t   p2ShootTimer;

    // Фаза 3
    int16_t   p3Hp;
    uint8_t   laserCharge;
    bool      laserFiring;
    uint8_t   laserTimer;

    // Общее
    uint8_t   hitFlash;
    uint16_t  timer;
    uint8_t   dyingTimer;
    uint8_t   dyingExplTimer;
} boss;

#define BOSS_PARK_Y   (GAME_TOP + 5)

// ============================================================
//  ВОЛНЫ — вспомогательные
// ============================================================
static bool _complete   = false;
static bool _bossActive = false;

static void spawnStingersA(int count, const int* xs) {
    for (int i = 0; i < count; i++)
        enemy_spawn(ETYPE_STINGER, PAT_A_DIVE,
                    (float)xs[i], -20.0f, 0.0f, 3.0f, 0);
}

static void spawnHeavyFormation(int count, float startX, float spacingX) {
    for (int i = 0; i < count; i++)
        enemy_spawn(ETYPE_HEAVY, PAT_B_HLINE,
                    startX + i * spacingX, -30.0f,
                    0.0f, 0.8f, 60, (float)i * spacingX);
    formation.active  = true;
    formation.broken  = false;
    formation.leaderX = startX;
    formation.targetX = (float)(30 + random(0, SCR_W - 60));
    formation.count   = (uint8_t)count;
}

static void spawnCrasher(float x, float stepDir) {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) {
            enemies[i].active        = true;
            enemies[i].type          = ETYPE_CRASHER;
            enemies[i].pattern       = PAT_C_ZIGZAG;
            enemies[i].x             = x;
            enemies[i].y             = -20.0f;
            enemies[i].hp            = HP_CRASHER;
            enemies[i].hitFlash      = 0;
            enemies[i].speedY        = 0.8f;
            enemies[i].stepX         = stepDir * 1.8f;
            enemies[i].shootTimer    = 20;
            enemies[i].shootInterval = 30;
            enemies[i].kamikazeActive= false;
            return;
        }
    }
}

static void spawnSnake(int count, float leadX) {
    for (int i = 0; i < count; i++) {
        enemy_spawn(ETYPE_STINGER, PAT_D_SNAKE,
                    leadX, -20.0f - i * 20.0f, 0.0f, 1.2f, 0);
        // snakeIdx устанавливается здесь
        for (int k = MAX_ENEMIES - 1; k >= 0; k--) {
            if (enemies[k].active && enemies[k].pattern == PAT_D_SNAKE &&
                enemies[k].snakeIdx == 0 && i > 0) {
                enemies[k].snakeIdx = (uint8_t)i;
                break;
            }
        }
    }
}

static void spawnKamikaze(int count, const int* xs) {
    for (int i = 0; i < count; i++)
        enemy_spawn(ETYPE_STINGER, PAT_E_KAMIKAZE,
                    (float)xs[i], -20.0f, 0.0f, 2.5f, 0);
}

// ============================================================
//  БОСС — инициализация
// ============================================================
static void boss_start() {
    memset(&boss, 0, sizeof(boss));
    boss.active        = true;
    boss.phase         = BOSS_ENTER;
    boss.x             = (SCR_W - BOSS_P1_W) / 2.0f;
    boss.y             = -(float)BOSS_P1_H - 5.0f;
    boss.targetY       = BOSS_PARK_Y;
    boss.p1Hp          = BOSS_P1_HP;
    boss.p2HpL         = BOSS_P2_HP;
    boss.p2HpR         = BOSS_P2_HP;
    boss.p3Hp          = BOSS_P3_HP;
    boss.p1ShootTimer  = 60;
    boss.p2ShootTimer  = 80;
    _bossActive        = true;
}

// ============================================================
//  БОСС — стрельба
// ============================================================
static void bossShootNose(uint8_t side) {
    float gx = boss.x + (side == 0 ? P1_GUN_L_OFFX : P1_GUN_R_OFFX);
    float gy = boss.y + P1_GUN_Y_OFF;
    enemy_bullet_fire(gx, gy, 0.0f, (float)E_BULLET_SPEED, 1);
}

static void bossShootFan(bool leftGun) {
    // Спот выстрела: нижняя часть крыла P2 спрайта
    // P2 рисуется по тому же boss.x что и P3
    float gx = boss.x + (leftGun ? P2_GUN_L_OFFX : P2_GUN_R_OFFX);
    float gy = boss.y + P2_GUN_Y_OFF;
    const float angles[] = {-15.0f, 0.0f, 15.0f};
    float spd = ENERGY_BULLET_SPEED * 0.55f;
    for (int i = 0; i < 3; i++) {
        float rad = angles[i] * 3.14159f / 180.0f;
        enemy_bullet_fire(gx, gy, sinf(rad)*spd, cosf(rad)*spd, 3);
    }
}

// ============================================================
//  БОСС — нанесение урона
// ============================================================
static void bossHit(uint8_t part, uint8_t damage) {
    boss.hitFlash = HIT_FLASH_FRAMES;
    if (part == 0) {
        if (boss.phase == BOSS_PHASE1) {
            boss.p1Hp -= damage;
            if (boss.p1Hp <= 0) { boss.phase = BOSS_P1_DYING; boss.dyingTimer = 0; }
        } else if (boss.phase == BOSS_PHASE3) {
            boss.p3Hp -= damage;
            if (boss.p3Hp <= 0) { boss.phase = BOSS_DEAD; boss.dyingTimer = 0; }
        }
    } else if (part == 1 && !boss.p2LDead) {
        boss.p2HpL -= damage;
        if (boss.p2HpL <= 0) {
            boss.p2LDead = true;
            spawn_explosion(boss.x + P2_GUN_L_OFFX, boss.y + P2_GUN_Y_OFF, 1);
        }
    } else if (part == 2 && !boss.p2RDead) {
        boss.p2HpR -= damage;
        if (boss.p2HpR <= 0) {
            boss.p2RDead = true;
            spawn_explosion(boss.x + P2_GUN_R_OFFX, boss.y + P2_GUN_Y_OFF, 1);
        }
    }
    // Обе пушки фазы 2 уничтожены → фаза 3
    if (boss.phase == BOSS_PHASE2 && boss.p2LDead && boss.p2RDead) {
        boss.phase       = BOSS_PHASE3;
        // P3 = 170px, центрируем: x = SCR_W/2 - 170/2 = 0
        boss.x           = (SCR_W - BOSS_P3_W) / 2.0f;  // = 0
        boss.laserCharge = 0;
        boss.laserFiring = false;
        boss.laserTimer  = 0;
    }
}

// ============================================================
//  БОСС — хитбокс
// ============================================================
static bool bossGetHitbox(uint8_t part,
                           float& hx, float& hy,
                           uint8_t& hw, uint8_t& hh) {
    if (!boss.active) return false;
    switch (part) {
        case 0:
            if (boss.phase == BOSS_PHASE1) {
                // Хитбокс = кабина, верхняя часть спрайта P1
                hw = P1_CABIN_W; hh = P1_CABIN_H;
                hx = boss.x + P1_CABIN_X;
                hy = boss.y + P1_CABIN_Y;
                return true;
            }
            if (boss.phase == BOSS_PHASE3) {
                hw=32; hh=32;
                hx=boss.x+P3_CORE_OFFX-16; hy=boss.y+P3_CORE_Y_OFF;
                return true;
            }
            return false;
        case 1:  // левая пушка: рисуется от boss.x - BOSS_P2_LC_W = 0
            if (boss.phase == BOSS_PHASE2 && !boss.p2LDead) {
                hw = (uint8_t)BOSS_P2_LC_W;
                hh = (uint8_t)BOSS_P2_LC_H;
                hx = boss.x - (float)BOSS_P2_LC_W;   // = 0
                hy = boss.y;
                return true;
            }
            return false;
        case 2:  // правая пушка: рисуется от boss.x + BOSS_P2_W = 116
            if (boss.phase == BOSS_PHASE2 && !boss.p2RDead) {
                hw = (uint8_t)BOSS_P2_RC_W;
                hh = (uint8_t)BOSS_P2_RC_H;
                hx = boss.x + (float)BOSS_P2_W;       // = 116
                hy = boss.y;
                return true;
            }
            return false;
    }
    return false;
}

// ============================================================
//  БОСС — апдейт
// ============================================================
static void bossUpdate() {
    if (!boss.active) return;
    boss.timer++;
    if (boss.hitFlash > 0) boss.hitFlash--;

    // Въезд
    if (boss.phase == BOSS_ENTER || boss.y < boss.targetY) {
        boss.y += BOSS_ENTER_SPEED;
        if (boss.y >= boss.targetY) {
            boss.y = boss.targetY;
            if (boss.phase == BOSS_ENTER) boss.phase = BOSS_PHASE1;
        }
        return;
    }

    // Фаза 1
    if (boss.phase == BOSS_PHASE1) {
        if (boss.p1ShootTimer > 0) boss.p1ShootTimer--;
        else {
            bossShootNose(boss.p1ShootSide);
            boss.p1ShootSide  = 1 - boss.p1ShootSide;
            boss.p1ShootTimer = 40;
        }
        return;
    }

    // Фаза 1 умирает
    if (boss.phase == BOSS_P1_DYING) {
        boss.dyingTimer++;
        if (boss.dyingExplTimer > 0) boss.dyingExplTimer--;
        else {
            spawn_explosion(boss.x + random(10, (int)BOSS_P1_W-10),
                            boss.y + random(5, 40), 0);
            boss.dyingExplTimer = 6;
        }
        if (boss.dyingTimer >= 90) {
            // Фаза 2: boss.x = BOSS_P2_X_CENTER (54) — центр экрана для P2
            // Пушки рисуются относительно boss.x: левая на -54, правая на +62
            boss.phase        = BOSS_PHASE2;
            boss.timer        = 0;
            boss.dyingTimer   = 0;
            boss.x            = (float)BOSS_P2_X_CENTER;
            boss.y            = -(float)BOSS_P2_H - 5.0f;  // въезжает сверху
            boss.targetY      = BOSS_PARK_Y;
            boss.p2ShootTimer = 80;
        }
        return;
    }

    // Фаза 2: P3 корпус + P2 крылья поверх
    if (boss.phase == BOSS_PHASE2) {
        // Стреляет только когда доехал
        if (boss.p2ShootTimer > 0) boss.p2ShootTimer--;
        else {
            if (!boss.p2LDead) bossShootFan(true);
            if (!boss.p2RDead) bossShootFan(false);
            boss.p2ShootTimer = 70;
        }
        return;
    }

    // Фаза 3: только P3
    if (boss.phase == BOSS_PHASE3) {
        if (!boss.laserFiring) {
            if (boss.laserCharge < BOSS_LASER_CHARGE_FRAMES)
                boss.laserCharge++;
            else {
                boss.laserFiring = true;
                boss.laserTimer  = BOSS_LASER_DURATION;
                boss.laserCharge = 0;
                // Коллизия лазера с игроком — проверяем здесь
            }
        } else {
            // Урон игроку от лазера каждые 10 кадров
            if (boss.laserTimer % 10 == 0) {
                int16_t lx = (int16_t)(boss.x + P3_CORE_OFFX - BOSS_LASER_W / 2);
                float px = player.x;
                float py = (float)player.y;
                if (px + PLAYER_W > lx && px < lx + BOSS_LASER_W &&
                    py + PLAYER_H > boss.y + P3_CORE_Y_OFF + 20) {
                    player_take_hit();
                }
            }
            if (boss.laserTimer > 0) boss.laserTimer--;
            else boss.laserFiring = false;
        }
        return;
    }

    // Смерть босса
    if (boss.phase == BOSS_DEAD) {
        boss.dyingTimer++;
        if (boss.dyingExplTimer > 0) boss.dyingExplTimer--;
        else {
            spawn_explosion(boss.x + random(0, (int)BOSS_P3_W),
                            boss.y + random(0, (int)BOSS_P3_H),
                            (uint8_t)random(0, 3));
            boss.dyingExplTimer = 5;
        }
        if (boss.dyingTimer >= 150) {
            boss.active = false;
            _bossActive = false;
            player.score += SCORE_BOSS;
            level_complete();
        }
    }
}

// ============================================================
//  level1_draw_boss — вызывается из game_draw()
// ============================================================
void level1_draw_boss() {
    if (!boss.active) return;

    bool flash = (boss.hitFlash > 0 && (boss.hitFlash % 2 == 0));
    int16_t bx = (int16_t)boss.x;
    int16_t by = (int16_t)boss.y;

    if (boss.phase == BOSS_ENTER ||
        boss.phase == BOSS_PHASE1 ||
        boss.phase == BOSS_P1_DYING) {
        // Только P1 спрайт
        flash ? drawSpriteToFBWhite(SPR_BOSS_P1, SPR_BOSS_P1_W, SPR_BOSS_P1_H, bx, by)
              : drawSpriteToFB(SPR_BOSS_P1, SPR_BOSS_P1_W, SPR_BOSS_P1_H, bx, by, PAL_BOSS_P1);
        return;
    }

    if (boss.phase == BOSS_PHASE2) {
        // Раскладка: левая пушка | центр P2 | правая пушка
        // boss.x = 54  (BOSS_P2_X_CENTER)
        // Левая пушка:  x = bx - BOSS_P2_LC_W = 54 - 54 = 0
        // Центр P2:     x = bx                = 54
        // Правая пушка: x = bx + BOSS_P2_W    = 54 + 62 = 116

        int16_t lcx = bx - (int16_t)BOSS_P2_LC_W;   // = 0
        int16_t rcx = bx + (int16_t)BOSS_P2_W;       // = 116

        // Центральная часть (всегда)
        flash ? drawSpriteToFBWhite(SPR_BOSS_P2, SPR_BOSS_P2_W, SPR_BOSS_P2_H, bx, by)
              : drawSpriteToFB(SPR_BOSS_P2, SPR_BOSS_P2_W, SPR_BOSS_P2_H, bx, by, PAL_BOSS_P2);

        // Левая пушка (если жива)
        if (!boss.p2LDead)
            flash ? drawSpriteToFBWhite(SPR_BOSS_P2_LCANNON,
                                        SPR_BOSS_P2_LCANNON_W, SPR_BOSS_P2_LCANNON_H, lcx, by)
                  : drawSpriteToFB(SPR_BOSS_P2_LCANNON,
                                   SPR_BOSS_P2_LCANNON_W, SPR_BOSS_P2_LCANNON_H,
                                   lcx, by, PAL_BOSS_P2_LCANNON);

        // Правая пушка (если жива)
        if (!boss.p2RDead)
            flash ? drawSpriteToFBWhite(SPR_BOSS_P2_RCANNON,
                                        SPR_BOSS_P2_RCANNON_W, SPR_BOSS_P2_RCANNON_H, rcx, by)
                  : drawSpriteToFB(SPR_BOSS_P2_RCANNON,
                                   SPR_BOSS_P2_RCANNON_W, SPR_BOSS_P2_RCANNON_H,
                                   rcx, by, PAL_BOSS_P2_RCANNON);
        return;
    }

    if (boss.phase == BOSS_PHASE3 || boss.phase == BOSS_DEAD) {
        // Только P3
        flash ? drawSpriteToFBWhite(SPR_BOSS_P3, SPR_BOSS_P3_W, SPR_BOSS_P3_H, bx, by)
              : drawSpriteToFB(SPR_BOSS_P3, SPR_BOSS_P3_W, SPR_BOSS_P3_H, bx, by, PAL_BOSS_P3);

        // Свечение ядра при зарядке
        if (!boss.laserFiring && boss.laserCharge > 0) {
            float t = (float)boss.laserCharge / BOSS_LASER_CHARGE_FRAMES;
            int16_t cx = bx + P3_CORE_OFFX;
            int16_t cy = by + P3_CORE_Y_OFF + 8;
            uint8_t r  = (uint8_t)(4 + t * 12);
            uint16_t gc = fb.color565(0, (uint8_t)(t * 80), (uint8_t)(t * 255));
            fb.fillCircle(cx, cy, r,     gc);
            fb.fillCircle(cx, cy, r / 2, 0x07FF);
        }

        // Лазер
        if (boss.laserFiring) {
            int16_t lx  = bx + P3_CORE_OFFX - BOSS_LASER_W / 2;
            int16_t ly  = by + P3_CORE_Y_OFF + 20;
            int16_t len = GAME_BOT - ly;
            if (len > 0) {
                fb.fillRect(lx,     ly, BOSS_LASER_W,     len, 0x07FF);
                fb.fillRect(lx + 3, ly, BOSS_LASER_W - 6, len, 0xFFFF);
            }
        }
    }
}

// ============================================================
//  Публичные функции коллизий — вызываются из sirius.cpp
// ============================================================
void level1_check_player_bullets() {
    if (!boss.active) return;
    for (int b = 0; b < MAX_P_BULLETS; b++) {
        if (!pBullets[b].active) continue;
        float hx; float hy; uint8_t hw; uint8_t hh;
        for (uint8_t part = 0; part <= 2; part++) {
            if (bossGetHitbox(part, hx, hy, hw, hh)) {
                if (aabb_hit(pBullets[b].x, pBullets[b].y, 2, 8, hx, hy, hw, hh)) {
                    pBullets[b].active = false;
                    bossHit(part, 1);
                    audio_play(SFX_ENEMY_HIT);
                    break;
                }
            }
        }
    }
}

void level1_check_charge(float cx, float cy, uint8_t radius, uint8_t damage) {
    if (!boss.active) return;
    float hx; float hy; uint8_t hw; uint8_t hh;
    float bx = cx - radius, by = cy - radius;
    uint8_t br = radius * 2;
    for (uint8_t part = 0; part <= 2; part++) {
        if (bossGetHitbox(part, hx, hy, hw, hh)) {
            if (aabb_hit(bx, by, br, br, hx, hy, hw, hh)) {
                bossHit(part, damage);
                audio_play(SFX_ENEMY_HIT);
                // Сигнализируем что снаряд попал — sirius.cpp деактивирует
                player.chargeBall.active = false;
                break;
            }
        }
    }
}

void level1_check_laser(float lx, float ly, uint8_t lw, uint8_t lh) {
    if (!boss.active || boss.phase == BOSS_PHASE2) return;
    if (frameCount % 5 != 0) return;  // урон раз в 5 кадров
    float hx; float hy; uint8_t hw; uint8_t hh;
    if (bossGetHitbox(0, hx, hy, hw, hh)) {
        if (aabb_hit(lx, ly, lw, lh, hx, hy, hw, hh)) {
            bossHit(0, 1);
            audio_play(SFX_ENEMY_HIT);
        }
    }
}

// ============================================================
//  СКРИПТ ВОЛН — level1_update
// ============================================================
void level1_init() {
    _complete   = false;
    _bossActive = false;
    memset(&boss, 0, sizeof(boss));
}

void level1_update(int fc) {
    // Если босс активен — только его апдейт
    if (_bossActive) {
        bossUpdate();
        return;
    }

    // ── ВОЛНА 1: Разминка ───────────────────────────────────
    if (fc == 60)  { const int xs[]={70,250};      spawnStingersA(2,xs); }
    if (fc == 150) { const int xs[]={160};          spawnStingersA(1,xs); }
    if (fc == 220) { const int xs[]={40,130,280};   spawnStingersA(3,xs); }
    if (fc == 310) {
        enemy_spawn(ETYPE_HEAVY, PAT_B_HLINE, 130.0f, -30.0f, 0.0f, 0.8f, 70);
    }

    // ── ВОЛНА 2: Строй + Crasher + камикадзе ───────────────
    if (fc == 400) { spawnSnake(3, 160.0f); }
    if (fc == 500) { spawnCrasher(25.0f, 1.0f); }
    if (fc == 580) { const int xs[]={50};  spawnKamikaze(1,xs); }
    if (fc == 620) { const int xs[]={270}; spawnKamikaze(1,xs); }

    // ── ВОЛНА 3: Стена Heavy + зеркальный Crasher ──────────
    if (fc == 660) { spawnHeavyFormation(3, 20.0f, 50.0f); }
    if (fc == 760) { spawnCrasher(20.0f, 1.0f); spawnCrasher(122.0f, -1.0f); }
    if (fc == 850) { const int xs[]={55,110,165}; spawnStingersA(3,xs); }
    if (fc == 930) { const int xs[]={80,240};     spawnKamikaze(2,xs); }

    // ── ВОЛНА 4: Финал перед боссом ────────────────────────
    if (fc == 1010) { spawnHeavyFormation(3, 15.0f, 52.0f); }
    if (fc == 1100) {
        spawnCrasher(20.0f, 1.0f); spawnCrasher(122.0f, -1.0f);
        const int xs[]={80}; spawnStingersA(1,xs);
    }
    if (fc == 1180) { const int xs[]={40,160}; spawnKamikaze(2,xs); }
    if (fc >= 1230 && fc <= 1320 && (fc-1230)%15==0) {
        const int xs[]={(int)random(20,150)}; spawnStingersA(1,xs);
    }

    // ── БОСС ────────────────────────────────────────────────
    if (fc == 1400 && !_bossActive) boss_start();
}