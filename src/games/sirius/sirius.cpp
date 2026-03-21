#include "sirius.h"
#include "sprites.h"
#include "display.h"
#include "joystick.h"
#include "audio.h"
#include "sdcard.h"
#include "level1.h"
#include "config.h"
#include <math.h>

// ============================================================
//  sirius.cpp — ТОЛЬКО общая игровая механика
//
//  Всё специфичное для уровня (волны, босс, его коллизии)
//  находится в level1.cpp.
// ============================================================

// ===== ГЛОБАЛЬНЫЕ ОБЪЕКТЫ =====
Player    player;
Enemy     enemies[MAX_ENEMIES];
Bullet    pBullets[MAX_P_BULLETS];
Bullet    eBullets[MAX_E_BULLETS];
Explosion explosions[MAX_EXPLOSIONS];
Formation formation;
GameState gameState;
int       frameCount;
bool      nastyaMode;

// ===== ФОНОВЫЕ ЗВЁЗДЫ =====
static struct Star {
    uint8_t  x;
    int16_t  y;
    uint8_t  speed;
    uint16_t color;
} stars[STAR_COUNT];

// ===== ПАУЗА =====
static int pauseSettingSel = 0;

// ============================================================
//  Инициализация
// ============================================================
void game_init() {
    memset(enemies,    0, sizeof(enemies));
    memset(pBullets,   0, sizeof(pBullets));
    memset(eBullets,   0, sizeof(eBullets));
    memset(explosions, 0, sizeof(explosions));
    memset(&formation, 0, sizeof(formation));

    player.x            = (SCR_W - PLAYER_W) / 2.0f;
    player.y            = GAME_BOT - PLAYER_H - 2;
    player.lives        = PLAYER_LIVES;
    player.score        = 0;
    player.hiScore      = sdcard_ready() ? sdcard_load_hiscore() : 0;
    player.invTimer     = 0;
    player.shieldActive = false;
    player.shieldTimer  = 0;
    player.laserTimer   = 0;
    player.chargeFrames = 0;
    player.chargeFiring = false;
    player.chargeBall.active = false;

    nastyaMode = false;

    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].x     = random(0, SCR_W);
        stars[i].y     = random(GAME_TOP, GAME_BOT);
        stars[i].speed = (i % 3 == 0) ? 2 : 1;
        uint8_t bri    = 80 + random(0, 80);
        stars[i].color = fb.color565(bri, bri, bri);
    }

    gameState  = STATE_PLAYING;
    frameCount = 0;

    level1_init();
}

// ============================================================
//  Публичные вспомогательные (вызываются из level1.cpp)
// ============================================================
bool aabb_hit(float ax, float ay, uint8_t aw, uint8_t ah,
              float bx, float by, uint8_t bw, uint8_t bh) {
    uint8_t sAW = aw / 5, sAH = ah / 5;
    uint8_t sBW = bw / 5, sBH = bh / 5;
    return (ax + sAW) < (bx + bw - sBW) &&
           (ax + aw - sAW) > (bx + sBW) &&
           (ay + sAH) < (by + bh - sBH) &&
           (ay + ah - sAH) > (by + sBH);
}

void spawn_explosion(float x, float y, uint8_t size) {
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (!explosions[i].active) {
            explosions[i].active = true;
            explosions[i].x      = x;
            explosions[i].y      = y;
            explosions[i].frame  = 0;
            explosions[i].size   = size;
            explosions[i].timer  = 2;  // 2 кадра на фрейм = быстрее
            return;
        }
    }
}

void player_bullet_fire(float x, float y) {
    for (int i = 0; i < MAX_P_BULLETS; i++) {
        if (!pBullets[i].active) {
            pBullets[i].active = true;
            pBullets[i].x      = x;
            pBullets[i].y      = y;
            pBullets[i].vx     = 0.0f;
            pBullets[i].vy     = -(float)P_BULLET_SPEED;
            pBullets[i].type   = 0;
            pBullets[i].damage = 1;
            return;
        }
    }
}

void enemy_bullet_fire(float x, float y, float vx, float vy, uint8_t type) {
    for (int i = 0; i < MAX_E_BULLETS; i++) {
        if (!eBullets[i].active) {
            eBullets[i].active = true;
            eBullets[i].x      = x;
            eBullets[i].y      = y;
            eBullets[i].vx     = vx;
            eBullets[i].vy     = vy;
            eBullets[i].type   = type;
            eBullets[i].damage = 1;
            return;
        }
    }
}

void enemy_spawn(uint8_t type, uint8_t pattern,
                 float x, float y,
                 float speedX, float speedY,
                 uint8_t shootInterval,
                 float formOffsetX) {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) {
            Enemy& e        = enemies[i];
            e.active        = true;
            e.type          = type;
            e.pattern       = pattern;
            e.x             = x;
            e.y             = y;
            e.speedX        = speedX;
            e.speedY        = speedY;
            e.shootTimer    = shootInterval + random(0, 20);
            e.shootInterval = shootInterval;
            e.hitFlash      = 0;
            e.formationMode = false;
            e.kamikazeActive= false;
            e.stepX         = (x < SCR_W / 2) ? 1.8f : -1.8f;
            e.angle         = 0.0f;
            e.snakeIdx      = 0;
            e.formOffsetX   = formOffsetX;
            switch (type) {
                case ETYPE_STINGER: e.hp = HP_STINGER; break;
                case ETYPE_HEAVY:   e.hp = HP_HEAVY;   break;
                case ETYPE_CRASHER: e.hp = HP_CRASHER;  break;
                default:            e.hp = 1;           break;
            }
            return;
        }
    }
}

void player_take_hit() {
    if (player.invTimer > 0 || nastyaMode) return;
    player.lives--;
    spawn_explosion(player.x + PLAYER_W/2, (float)player.y + PLAYER_H/2, 2);
    audio_play(SFX_PLAYER_HIT);
    player.invTimer = PLAYER_INV_FRAMES;
    if (player.lives <= 0) {
        audio_play(SFX_EXPLOSION);
        gameState = STATE_GAME_OVER;
        if (player.score > player.hiScore) {
            player.hiScore = player.score;
            if (sdcard_ready()) sdcard_save_hiscore(player.hiScore);
        }
    } else {
        gameState = STATE_PLAYER_DEAD;
    }
}

void level_complete() {
    gameState = STATE_STAGE_CLEAR;
    audio_play(SFX_STAGE_CLEAR);
}

// ============================================================
//  Движение врагов
// ============================================================
static void update_enemy_movement(Enemy& e) {
    float px = player.x + PLAYER_W / 2.0f;

    switch (e.pattern) {
        case PAT_A_DIVE:
            e.y += e.speedY;
            if (e.y > 40) {
                if (e.x < px) e.x += 1.2f;
                else if (e.x > px) e.x -= 1.2f;
            }
            break;

        case PAT_B_HLINE:
            if (formation.active && !formation.broken) {
                float dx = formation.targetX - formation.leaderX;
                formation.leaderX += constrain(dx, -1.5f, 1.5f);
                if (fabsf(dx) < 2.0f)
                    formation.targetX = (float)(30 + random(0, SCR_W - 60));
                e.x = formation.leaderX + e.formOffsetX;
                e.y += 0.8f;
                if (e.y > 160 || e.hitFlash > 0) {
                    formation.broken = true;
                    formation.active = false;
                }
            } else {
                e.y += 0.8f;
                if (e.x < px) e.x += 0.8f;
                else e.x -= 0.8f;
            }
            break;

        case PAT_C_ZIGZAG:
            e.x += e.stepX;
            e.y += 0.8f;
            if (e.x <= 15 || e.x >= SCR_W - CRASHER_W - 15)
                e.stepX = -e.stepX;
            break;

        case PAT_D_SNAKE:
            e.angle += 0.06f;
            if (e.snakeIdx == 0) {
                e.x = (SCR_W / 2.0f) + sinf(e.angle) * 40.0f;
                e.y += 1.2f;
            } else {
                for (int k = 0; k < MAX_ENEMIES; k++) {
                    if (enemies[k].active &&
                        enemies[k].pattern == PAT_D_SNAKE &&
                        enemies[k].snakeIdx == 0) {
                        float targetX = enemies[k].x;
                        e.x += (targetX - e.x) * 0.12f;
                        e.y += 1.2f;
                        if (e.y < enemies[k].y - e.snakeIdx * 22.0f - 60)
                            e.y += 0.5f;
                        break;
                    }
                }
            }
            break;

        case PAT_E_KAMIKAZE:
            e.y += e.speedY;
            if (!e.kamikazeActive &&
                (e.y > KAMIKAZE_ACTIVATE_Y ||
                 fabsf(e.x - px) < KAMIKAZE_ACTIVATE_DIST)) {
                e.kamikazeActive = true;
            }
            if (e.kamikazeActive) {
                e.speedY = 6.0f;
                e.x += (px - e.x) / 10.0f;
            }
            break;

        default:
            e.y += e.speedY;
            break;
    }

    uint8_t ew = (e.type == ETYPE_STINGER) ? STINGER_W :
                 (e.type == ETYPE_HEAVY)   ? HEAVY_W   : CRASHER_W;
    e.x = constrain(e.x, 0.0f, (float)(SCR_W - ew));
}

// ============================================================
//  Стрельба врагов
// ============================================================
static void update_enemy_shoot(Enemy& e) {
    if (e.shootInterval == 0) return;
    if (e.shootTimer > 0) { e.shootTimer--; return; }
    e.shootTimer = e.shootInterval;

    float cx = e.x;
    float cy = e.y;

    switch (e.type) {
        case ETYPE_HEAVY: {
            float gx = cx + HEAVY_W / 2.0f;
            enemy_bullet_fire(gx, cy + HEAVY_H - 5, 0.0f, (float)E_BULLET_SPEED, 1);
            break;
        }
        case ETYPE_CRASHER: {
            float tx = player.x + PLAYER_W / 2.0f - (cx + CRASHER_W / 2.0f);
            float ty = (float)player.y - cy;
            float len = sqrtf(tx*tx + ty*ty);
            if (len > 0.1f) { tx /= len; ty /= len; }
            enemy_bullet_fire(cx + CRASHER_W / 2, cy + CRASHER_H - 5,
                              tx * ENERGY_BULLET_SPEED,
                              ty * ENERGY_BULLET_SPEED, 2);
            break;
        }
        default: break;
    }
}

// ============================================================
//  Обновление пуль
// ============================================================
static void update_bullets() {
    for (int i = 0; i < MAX_P_BULLETS; i++) {
        if (!pBullets[i].active) continue;
        pBullets[i].x += pBullets[i].vx;
        pBullets[i].y += pBullets[i].vy;
        if (pBullets[i].y < GAME_TOP - 10) pBullets[i].active = false;
    }
    for (int i = 0; i < MAX_E_BULLETS; i++) {
        if (!eBullets[i].active) continue;
        eBullets[i].x += eBullets[i].vx;
        eBullets[i].y += eBullets[i].vy;
        if (eBullets[i].y > GAME_BOT + 10 || eBullets[i].y < GAME_TOP - 10 ||
            eBullets[i].x < -10 || eBullets[i].x > SCR_W + 10)
            eBullets[i].active = false;
    }
}

// ============================================================
//  Взрывы — 8 фреймов, 2 кадра на фрейм → быстрее исчезают
// ============================================================
static void update_explosions() {
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (!explosions[i].active) continue;
        if (explosions[i].timer > 0) { explosions[i].timer--; continue; }
        explosions[i].frame++;
        explosions[i].timer = 2;
        if (explosions[i].frame >= 6) explosions[i].active = false;
    }
}

// ============================================================
//  Коллизии: пули игрока ↔ рядовые враги
//  Коллизии с боссом → level1.cpp через level1_check_player_bullets()
// ============================================================
static void check_bullet_enemy_collisions() {
    for (int b = 0; b < MAX_P_BULLETS; b++) {
        if (!pBullets[b].active) continue;
        for (int e = 0; e < MAX_ENEMIES; e++) {
            if (!enemies[e].active) continue;
            uint8_t ew, eh;
            switch (enemies[e].type) {
                case ETYPE_STINGER: ew=STINGER_W; eh=STINGER_H; break;
                case ETYPE_HEAVY:   ew=HEAVY_W;   eh=HEAVY_H;   break;
                default:            ew=CRASHER_W; eh=CRASHER_H; break;
            }
            if (aabb_hit(pBullets[b].x, pBullets[b].y, 2, 8,
                         enemies[e].x, enemies[e].y, ew, eh)) {
                pBullets[b].active    = false;
                enemies[e].hp        -= pBullets[b].damage;
                enemies[e].hitFlash   = HIT_FLASH_FRAMES;
                audio_play(SFX_ENEMY_HIT);
                if (enemies[e].hp <= 0) {
                    player.score += (enemies[e].type == ETYPE_STINGER) ? SCORE_STINGER :
                                    (enemies[e].type == ETYPE_HEAVY)   ? SCORE_HEAVY   : SCORE_CRASHER;
                    spawn_explosion(enemies[e].x + ew/2, enemies[e].y + eh/2, 1);
                    audio_play(SFX_EXPLOSION);
                    enemies[e].active = false;
                    if (enemies[e].type == ETYPE_HEAVY) {
                        formation.broken = true;
                        formation.active = false;
                    }
                }
                break;
            }
        }
    }
}

// ============================================================
//  Коллизии: пули/камикадзе врагов ↔ игрок
// ============================================================
static void check_player_hit_by_enemies() {
    if (player.invTimer > 0 || nastyaMode) return;
    float px = player.x, py = (float)player.y;

    for (int i = 0; i < MAX_E_BULLETS; i++) {
        if (!eBullets[i].active) continue;
        if (aabb_hit(eBullets[i].x, eBullets[i].y, 4, 6, px, py, PLAYER_W, PLAYER_H)) {
            if (player.shieldActive) { eBullets[i].active = false; continue; }
            eBullets[i].active = false;
            player_take_hit();
            return;
        }
    }

    for (int e = 0; e < MAX_ENEMIES; e++) {
        if (!enemies[e].active) continue;
        if (enemies[e].pattern != PAT_E_KAMIKAZE &&
            enemies[e].pattern != PAT_A_DIVE) continue;
        uint8_t ew = STINGER_W, eh = STINGER_H;
        if (aabb_hit(enemies[e].x, enemies[e].y, ew, eh, px, py, PLAYER_W, PLAYER_H)) {
            if (player.shieldActive) {
                enemies[e].active = false;
                spawn_explosion(enemies[e].x + ew/2, enemies[e].y + eh/2, 0);
                continue;
            }
            enemies[e].active = false;
            spawn_explosion(enemies[e].x + ew/2, enemies[e].y + eh/2, 0);
            player_take_hit();
            return;
        }
    }
}

// ============================================================
//  Управление игроком
// ============================================================
static void update_player_input() {
    int axis = joystick_axis_x();
    int spd  = nastyaMode ? PLAYER_SPEED * NASTYA_SPEED_MULT : PLAYER_SPEED;
    player.x += axis * spd;
    player.x  = constrain(player.x, 0.0f, (float)(SCR_W - PLAYER_W));

    // SW2 — обычный выстрел / удержание = заряд
    if (joystick_held(BTN_SW2) && !player.chargeFiring)
        player.chargeFrames++;

    if (!joystick_held(BTN_SW2) && player.chargeFrames > 0) {
        if (player.chargeFrames < CHARGE_TAP_FRAMES) {
            player_bullet_fire(player.x + PLAYER_W / 2 - 1, (float)player.y);
            audio_play(SFX_SHOOT);
        } else {
            uint8_t pwr = (player.chargeFrames >= CHARGE_MAX_FRAMES) ? 1 : 0;
            player.chargeBall.active = true;
            player.chargeBall.x      = player.x + PLAYER_W / 2.0f;
            player.chargeBall.y      = (float)player.y - 5;
            player.chargeBall.radius = pwr ? CHARGE_BALL_MAX_R : CHARGE_BALL_MIN_R;
            player.chargeBall.power  = pwr;
            audio_play(SFX_CHARGE_FIRE);
        }
        player.chargeFrames = 0;
    }

    // SW1 — обычный выстрел (тап)
    if (joystick_just_pressed(BTN_SW1)) {
        player_bullet_fire(player.x + PLAYER_W / 2 - 1, (float)player.y);
        audio_play(SFX_SHOOT);
    }

    // SW4 — лазер
    if (joystick_just_pressed(BTN_SW4) && player.laserTimer <= 0) {
        player.laserTimer = LASER_DURATION_FRAMES;
        audio_play(SFX_BOMB);
    }

    // SW3 — щит
    if (joystick_just_pressed(BTN_SW3) && !player.shieldActive) {
        player.shieldActive = true;
        player.shieldTimer  = SHIELD_DURATION_FRAMES;
        audio_play(SFX_EXTRA_LIFE);
    }

    // SW6 — пауза
    if (joystick_just_pressed(BTN_SW6)) {
        if (gameState == STATE_PLAYING) gameState = STATE_PAUSED;
        else if (gameState == STATE_PAUSED) gameState = STATE_PLAYING;
    }
}

static void update_player_timers() {
    if (player.invTimer   > 0) player.invTimer--;
    if (player.laserTimer > 0) player.laserTimer--;
    if (player.shieldTimer > 0) {
        player.shieldTimer--;
        if (player.shieldTimer == 30) audio_play(SFX_SHIELD_END);
        if (player.shieldTimer <= 0) player.shieldActive = false;
    }

    // Заряженный снаряд — движение + коллизии
    if (player.chargeBall.active) {
        player.chargeBall.y -= CHARGE_PROJ_SPEED;
        if (player.chargeBall.y < GAME_TOP - 20) {
            player.chargeBall.active = false;
        } else {
            // Коллизия с рядовыми врагами
            for (int e = 0; e < MAX_ENEMIES; e++) {
                if (!enemies[e].active) continue;
                uint8_t ew, eh;
                switch (enemies[e].type) {
                    case ETYPE_STINGER: ew=STINGER_W; eh=STINGER_H; break;
                    case ETYPE_HEAVY:   ew=HEAVY_W;   eh=HEAVY_H;   break;
                    default:            ew=CRASHER_W; eh=CRASHER_H; break;
                }
                float bx = player.chargeBall.x - player.chargeBall.radius;
                float by = player.chargeBall.y - player.chargeBall.radius;
                uint8_t br = player.chargeBall.radius * 2;
                if (aabb_hit(bx, by, br, br, enemies[e].x, enemies[e].y, ew, eh)) {
                    uint8_t dmg = player.chargeBall.power ? CHARGE_FULL_DAMAGE : CHARGE_BASE_DAMAGE;
                    enemies[e].hp     -= dmg;
                    enemies[e].hitFlash = HIT_FLASH_FRAMES;
                    if (enemies[e].hp <= 0) {
                        player.score += (enemies[e].type == ETYPE_STINGER) ? SCORE_STINGER :
                                        (enemies[e].type == ETYPE_HEAVY)   ? SCORE_HEAVY : SCORE_CRASHER;
                        spawn_explosion(enemies[e].x + ew/2, enemies[e].y + eh/2, 1);
                        enemies[e].active = false;
                    }
                    player.chargeBall.active = false;
                    audio_play(SFX_ENEMY_HIT);
                    break;
                }
            }
            // Коллизия заряда с боссом — через level1
            if (player.chargeBall.active)
                level1_check_charge(player.chargeBall.x, player.chargeBall.y,
                                    player.chargeBall.radius,
                                    player.chargeBall.power ? CHARGE_FULL_DAMAGE : CHARGE_BASE_DAMAGE);
        }
    }

    // Лазер — урон рядовым врагам
    if (player.laserTimer > 0) {
        float lx = player.x + PLAYER_W / 2 - LASER_WIDTH_MAX / 2;
        for (int e = 0; e < MAX_ENEMIES; e++) {
            if (!enemies[e].active) continue;
            uint8_t ew, eh;
            switch (enemies[e].type) {
                case ETYPE_STINGER: ew=STINGER_W; eh=STINGER_H; break;
                case ETYPE_HEAVY:   ew=HEAVY_W;   eh=HEAVY_H;   break;
                default:            ew=CRASHER_W; eh=CRASHER_H; break;
            }
            if (aabb_hit(lx, (float)GAME_TOP, LASER_WIDTH_MAX,
                         (uint8_t)(player.y - GAME_TOP),
                         enemies[e].x, enemies[e].y, ew, eh)) {
                if (frameCount % 5 == 0) {
                    enemies[e].hp--;
                    enemies[e].hitFlash = HIT_FLASH_FRAMES;
                    if (enemies[e].hp <= 0) {
                        player.score += (enemies[e].type == ETYPE_STINGER) ? SCORE_STINGER :
                                        (enemies[e].type == ETYPE_HEAVY)   ? SCORE_HEAVY : SCORE_CRASHER;
                        spawn_explosion(enemies[e].x + ew/2, enemies[e].y + eh/2, 1);
                        enemies[e].active = false;
                    }
                }
            }
        }
        // Лазер → урон боссу через level1
        level1_check_laser(lx, (float)GAME_TOP, LASER_WIDTH_MAX,
                           (uint8_t)(player.y - GAME_TOP));
    }
}

// ============================================================
//  Пауза
// ============================================================
static void update_pause() {
    int nav = joystick_axis_y();
    static unsigned long lastNav = 0;
    if (millis() - lastNav > 200 && nav != 0) {
        pauseSettingSel = constrain(pauseSettingSel + nav, 0, 2);
        lastNav = millis();
    }
    int adj = joystick_axis_x();
    static unsigned long lastAdj = 0;
    if (millis() - lastAdj > 100 && adj != 0) {
        if (pauseSettingSel == 0)
            audio_set_volume(constrain(audio_get_volume() + adj * SETTINGS_STEP, 0, 255));
        else if (pauseSettingSel == 1)
            display_brightness(constrain(display_get_brightness() + adj * SETTINGS_STEP, 0, 255));
        lastAdj = millis();
    }
    if (joystick_just_pressed(BTN_SW1)) nastyaMode = !nastyaMode;
    if (joystick_just_pressed(BTN_SW6)) gameState = STATE_PLAYING;
}

// ============================================================
//  game_update
// ============================================================
void game_update() {
    if (gameState == STATE_PAUSED) { update_pause(); return; }

    if (gameState == STATE_PLAYER_DEAD) {
        frameCount++;
        if (frameCount % 90 == 0) {
            player.x = (SCR_W - PLAYER_W) / 2.0f;
            player.y = GAME_BOT - PLAYER_H - 2;
            player.invTimer = PLAYER_INV_FRAMES;
            gameState = STATE_PLAYING;
        }
        update_explosions();
        return;
    }

    if (gameState == STATE_GAME_OVER || gameState == STATE_STAGE_CLEAR) {
        if (joystick_just_pressed(BTN_SW6)) game_init();
        update_explosions();
        return;
    }

    // ── STATE_PLAYING ─────────────────────────────────────
    frameCount++;

    update_player_input();
    update_player_timers();

    // Скрипт уровня (волны + босс + его коллизии с пулями)
    level1_update(frameCount);

    // Рядовые враги
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) continue;
        if (enemies[i].hitFlash > 0) enemies[i].hitFlash--;
        update_enemy_movement(enemies[i]);
        update_enemy_shoot(enemies[i]);
        if (enemies[i].y > GAME_BOT + 10) enemies[i].active = false;
    }

    // Пули
    update_bullets();

    // Коллизии пуль игрока с рядовыми врагами
    check_bullet_enemy_collisions();
    // Коллизии пуль игрока с боссом — в level1_update через level1_check_player_bullets
    level1_check_player_bullets();

    // Попадания во игрока от рядовых врагов
    check_player_hit_by_enemies();

    // Взрывы
    update_explosions();

    // Звёзды
    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].y += stars[i].speed;
        if (stars[i].y >= GAME_BOT) {
            stars[i].y = GAME_TOP;
            stars[i].x = random(0, SCR_W);
        }
    }
}

// ============================================================
//  Рендер взрывов
// ============================================================
static void draw_explosions() {
    for (int i = 0; i < MAX_EXPLOSIONS; i++) {
        if (!explosions[i].active) continue;
        int16_t ex = (int16_t)explosions[i].x;
        int16_t ey = (int16_t)explosions[i].y;
        switch (explosions[i].size) {
            case 0:
                drawSpriteToFB(SPR_EXPL_S, SPR_EXPL_S_W, SPR_EXPL_S_H,
                               ex - SPR_EXPL_S_W/2, ey - SPR_EXPL_S_H/2, PAL_EXPL_S);
                break;
            case 1:
                drawSpriteToFB(SPR_EXPL_M, SPR_EXPL_M_W, SPR_EXPL_M_H,
                               ex - SPR_EXPL_M_W/2, ey - SPR_EXPL_M_H/2, PAL_EXPL_M);
                break;
            case 2:
                drawSpriteToFB(SPR_EXPL_L, SPR_EXPL_L_W, SPR_EXPL_L_H,
                               ex - SPR_EXPL_L_W/2, ey - SPR_EXPL_L_H/2, PAL_EXPL_L);
                break;
        }
    }
}

// ============================================================
//  HUD
// ============================================================
static void draw_hud() {
    fb.setTextDatum(TL_DATUM);
    fb.setTextColor(COL_WHITE);
    fb.setTextSize(1);
    fb.drawNumber(player.score,   4, 4);
    fb.setTextDatum(TR_DATUM);
    fb.setTextColor(COL_GOLD);
    fb.drawNumber(player.hiScore, SCR_W - 4, 4);
    for (int i = 0; i < player.lives; i++)
        spr_life_icon(4 + i * 12, GAME_BOT + 4);
    if (player.shieldActive) {
        uint8_t pct = (uint8_t)(player.shieldTimer * 60 / SHIELD_DURATION_FRAMES);
        pct = constrain(pct, 0, 60);
        fb.drawFastHLine(SCR_W/2 - 30, GAME_BOT + 10, 60, COL_DKGRAY);
        fb.drawFastHLine(SCR_W/2 - 30, GAME_BOT + 10, pct, COL_CYAN);
    }
    if (nastyaMode) {
        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(COL_GREEN);
        fb.drawString("NASTYA", SCR_W/2, 10);
    }
}

// ============================================================
//  game_draw
// ============================================================
void game_draw() {
    fb.fillSprite(COL_BLACK);

    for (int i = 0; i < STAR_COUNT; i++)
        spr_star(stars[i].x, stars[i].y, stars[i].color);

    // Рядовые враги
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) continue;
        int16_t ex = (int16_t)enemies[i].x;
        int16_t ey = (int16_t)enemies[i].y;
        bool flash = (enemies[i].hitFlash > 0 && (enemies[i].hitFlash % 2 == 0));
        switch (enemies[i].type) {
            case ETYPE_STINGER:
                flash ? drawSpriteToFBWhite(SPRITE_BEE, SPRITE_BEE_W, SPRITE_BEE_H, ex, ey)
                      : spr_bee(ex, ey, frameCount);
                break;
            case ETYPE_HEAVY:
                flash ? drawSpriteToFBWhite(SPRITE_BOSS, SPRITE_BOSS_W, SPRITE_BOSS_H, ex, ey)
                      : spr_boss(ex, ey, frameCount);
                break;
            case ETYPE_CRASHER:
                flash ? drawSpriteToFBWhite(SPRITE_BUTTERFLY, SPRITE_BUTTERFLY_W, SPRITE_BUTTERFLY_H, ex, ey)
                      : spr_butterfly(ex, ey, frameCount);
                break;
        }
    }

    // Босс — рисуется из level1
    level1_draw_boss();

    // Пули игрока
    for (int i = 0; i < MAX_P_BULLETS; i++) {
        if (!pBullets[i].active) continue;
        spr_player_bullet((int)pBullets[i].x, (int)pBullets[i].y);
    }

    // Пули врагов
    for (int i = 0; i < MAX_E_BULLETS; i++) {
        if (!eBullets[i].active) continue;
        int16_t bx = (int16_t)eBullets[i].x;
        int16_t by = (int16_t)eBullets[i].y;
        if (eBullets[i].type == 2 || eBullets[i].type == 3) {
            fb.fillCircle(bx, by, 4, 0x07FF);
            fb.fillCircle(bx, by, 2, 0xFFFF);
        } else {
            fb.fillRect(bx, by, 2, 7, 0xFD20);
            fb.drawPixel(bx,     by, 0xFFFF);
            fb.drawPixel(bx + 1, by, 0xFFFF);
        }
    }

    // Заряженный снаряд
    if (player.chargeBall.active) {
        uint16_t col = player.chargeBall.power ? 0x07FF : 0x03EF;
        fb.fillCircle((int)player.chargeBall.x, (int)player.chargeBall.y,
                      player.chargeBall.radius, col);
    }

    // Индикатор заряда на носу
    if (player.chargeFrames >= CHARGE_TAP_FRAMES) {
        float t = (float)min((int)player.chargeFrames, CHARGE_MAX_FRAMES) / CHARGE_MAX_FRAMES;
        uint8_t r = (uint8_t)(CHARGE_BALL_MIN_R + t * (CHARGE_BALL_MAX_R - CHARGE_BALL_MIN_R));
        fb.fillCircle((int)(player.x + PLAYER_W / 2), (int)player.y - 3,
                      r, t >= 1.0f ? 0x07FF : 0x03EF);
    }

    // Лазер игрока
    if (player.laserTimer > 0) {
        int16_t lx = (int16_t)(player.x + PLAYER_W / 2 - LASER_WIDTH_MAX / 2);
        fb.fillRect(lx, GAME_TOP, LASER_WIDTH_MAX, player.y - GAME_TOP, 0x07FF);
        fb.fillRect(lx + 2, GAME_TOP, LASER_WIDTH_MAX - 4, player.y - GAME_TOP, 0xFFFF);
    }

    // Игрок
    if (!(player.invTimer > 0 && (frameCount / 5) % 2 == 0))
        spr_player((int)player.x, player.y, false, frameCount);

    // Щит
    if (player.shieldActive) {
        uint8_t grow = (uint8_t)constrain(
            SHIELD_DURATION_FRAMES - player.shieldTimer, 0, SHIELD_GROW_FRAMES);
        uint8_t r = (uint8_t)(SHIELD_RADIUS * grow / SHIELD_GROW_FRAMES);
        if (r > 0)
            fb.drawCircle((int)(player.x + PLAYER_W/2), (int)(player.y + PLAYER_H/2),
                          r, 0x07FF);
    }

    draw_explosions();
    draw_hud();

    // ── ОВЕРЛЕИ ──────────────────────────────────────────────
    if (gameState == STATE_PAUSED) {
        fb.fillRect(20, SCR_H/2 - 70, SCR_W - 40, 140, 0x1082);
        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(COL_WHITE);
        fb.setTextSize(1);
        fb.drawString("PAUSE", SCR_W/2, SCR_H/2 - 55);
        const char* labels[] = {"VOLUME", "BRIGHTNESS", "NASTYA MODE"};
        int y0 = SCR_H/2 - 28;
        for (int i = 0; i < 3; i++) {
            uint16_t col = (i == pauseSettingSel) ? COL_YELLOW : COL_WHITE;
            fb.setTextColor(col);
            fb.setTextDatum(TL_DATUM);
            fb.drawString(labels[i], 28, y0 + i * 26);
            fb.setTextDatum(TR_DATUM);
            if (i == 0)      fb.drawNumber(audio_get_volume(),      SCR_W - 28, y0 + i * 26);
            else if (i == 1) fb.drawNumber(display_get_brightness(), SCR_W - 28, y0 + i * 26);
            else {
                fb.setTextColor(nastyaMode ? COL_GREEN : COL_LTGRAY);
                fb.drawString(nastyaMode ? "ON" : "OFF", SCR_W - 28, y0 + i * 26);
            }
        }
        fb.setTextColor(COL_LTGRAY);
        fb.setTextDatum(MC_DATUM);
        fb.drawString("SW1-NASTYA  SW6-RESUME", SCR_W/2, SCR_H/2 + 58);
    }

    if (gameState == STATE_GAME_OVER) {
        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(COL_RED);
        fb.setTextSize(2);
        fb.drawString("GAME OVER", SCR_W/2, SCR_H/2 - 20);
        fb.setTextSize(1);
        fb.setTextColor(COL_WHITE);
        fb.drawNumber(player.score, SCR_W/2, SCR_H/2 + 10);
        fb.setTextColor(COL_LTGRAY);
        fb.drawString("SW6 - RESTART", SCR_W/2, SCR_H/2 + 35);
    }

    if (gameState == STATE_STAGE_CLEAR) {
        fb.setTextDatum(MC_DATUM);
        fb.setTextColor(COL_GOLD);
        fb.setTextSize(2);
        fb.drawString("STAGE 1", SCR_W/2, SCR_H/2 - 30);
        fb.drawString("CLEAR",   SCR_W/2, SCR_H/2);
        fb.setTextSize(1);
        fb.setTextColor(COL_WHITE);
        fb.drawNumber(player.score, SCR_W/2, SCR_H/2 + 30);
        fb.setTextColor(COL_LTGRAY);
        fb.drawString("SW6 - RESTART", SCR_W/2, SCR_H/2 + 50);
    }
}
