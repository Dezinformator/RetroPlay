#include "sirius.h"
#include "sprites.h"
#include "display.h"
#include "joystick.h"
#include "sirius_audio.h"
#include "sirius_config.h"
#include "sdcard.h"
#include "level1.h"
#include <math.h>

// ============================================================
//  sirius.cpp — игровая механика
// ============================================================

Player         player;
Enemy          enemies[MAX_ENEMIES];
PlayerBullet   pBullets[MAX_P_BULLETS];
EnemyBullet    eBullets[MAX_E_BULLETS];
Explosion      explosions[MAX_EXPLOSIONS];
Powerup        powerups[MAX_POWERUPS];
ActiveEffects  fx;
GameState      gameState;
int            frameCount;
bool           nastyaMode;

static struct Star { uint8_t x; int16_t y; uint8_t spd; uint16_t col; } stars[STAR_COUNT];
static int pauseSel = 0;
static bool wantsMenu = false;  // флаг выхода в главное меню (SW5 на паузе)

// Счётчики системы дропов — объявляем здесь чтобы player_take_hit мог их сбросить
static uint8_t killsSinceWeapon = 0;
static uint8_t killsSinceAny    = 0;
static bool    weaponDropped    = false;

// ============================================================
//  Вспомогательные
// ============================================================
bool aabb_hit(float ax,float ay,uint8_t aw,uint8_t ah,
              float bx,float by,uint8_t bw,uint8_t bh) {
    uint8_t sx=aw/5,sy=ah/5,sx2=bw/5,sy2=bh/5;
    return (ax+sx)<(bx+bw-sx2)&&(ax+aw-sx)>(bx+sx2)&&
           (ay+sy)<(by+bh-sy2)&&(ay+ah-sy)>(by+sy2);
}

void spawn_explosion(float x,float y,uint8_t size) {
    for (int i=0;i<MAX_EXPLOSIONS;i++)
        if (!explosions[i].active) { explosions[i]={true,x,y,0,size,2}; return; }
}

void spawn_powerup_at(float x,float y,uint8_t type) {
    for (int i=0;i<MAX_POWERUPS;i++)
        if (!powerups[i].active) { powerups[i]={true,type,x,y}; return; }
}

void fire_player_bullet(float x,float y,float vx,float vy) {
    for (int i=0;i<MAX_P_BULLETS;i++)
        if (!pBullets[i].active) {
            pBullets[i]={true,x,y,vx,vy,0,false};
            return;
        }
}

void fire_crossed(float x,float y) {
    // Crossed летит прямо вверх с начальным кадром анимации
    for (int i=0;i<MAX_P_BULLETS;i++)
        if (!pBullets[i].active) {
            pBullets[i]={true,x,y,0,-(float)P_BULLET_SPEED,0,true};
            return;
        }
}

void enemy_bullet_fire(float x,float y,float vx,float vy,uint8_t type) {
    for (int i=0;i<MAX_E_BULLETS;i++)
        if (!eBullets[i].active) { eBullets[i]={true,x,y,vx,vy,type}; return; }
}

void player_take_hit() {
    if (player.invTimer>0||nastyaMode) return;
    if (fx.hasShield) { fx.hasShield=false; sirius_audio_play(SFX_SHIELD_END); return; }
    player.lives--;
    // Сбрасываем все оружейные бонусы при смерти
    fx.has3way=false; fx.hasLaser=false; fx.hasCrossed=false;
    fx.hasRapid=false; fx.bombs=0;
    // Сбрасываем счётчики дропа — после смерти оружие выпадет быстро
    killsSinceWeapon=0; killsSinceAny=0; weaponDropped=false;
    spawn_explosion(player.x+PLAYER_W/2.0f,(float)player.y+PLAYER_H/2.0f,2);
    sirius_audio_play(SFX_PLAYER_HIT);
    player.invTimer=PLAYER_INV_FRAMES;
    if (player.lives<=0) {
        sirius_audio_play(SFX_EXPLOSION);
        gameState=STATE_GAME_OVER;
        if (player.score>player.hiScore) {
            player.hiScore=player.score;
            if (sdcard_ready()) sdcard_save_hiscore(player.hiScore);
        }
    } else gameState=STATE_PLAYER_DEAD;
}

void level_complete() { gameState=STATE_STAGE_CLEAR; sirius_audio_play(SFX_STAGE_CLEAR); }

// ============================================================
//  Спавн врагов
// ============================================================
void enemy_spawn_strider(float x,float y,float speedY,uint8_t si) {
    for (int i=0;i<MAX_ENEMIES;i++)
        if (!enemies[i].active) {
            Enemy& e=enemies[i]; memset(&e,0,sizeof(e));
            e.active=true; e.type=ETYPE_STRIDER;
            e.x=x; e.y=y; e.speedY=speedY;
            e.hp=ENEMY_HP(ETYPE_STRIDER);
            e.shootTimer=si+(uint8_t)random(0,20);
            e.shootInterval=si;
            e.stepX=(x<SCR_W/2)?1.5f:-1.5f;
            return;
        }
}

void enemy_spawn_stinger_group(float* xs,uint8_t count,uint8_t groupId) {
    for (uint8_t i=0;i<count&&i<5;i++)
        for (int k=0;k<MAX_ENEMIES;k++)
            if (!enemies[k].active) {
                Enemy& e=enemies[k]; memset(&e,0,sizeof(e));
                e.active=true; e.type=ETYPE_A_STINGER;
                e.x=xs[i]; e.y=-(float)(i*30+20);
                e.targetX=xs[i]; e.targetY=(float)STINGER_HOLD_Y;
                e.speedY=2.5f; e.hp=ENEMY_HP(ETYPE_A_STINGER);
                e.stingState=STING_HOLDING;
                e.formIdx=i; e.formGroup=groupId; e.holdTimer=0;
                break;
            }
}

void enemy_spawn_octopus(float x,float y) {
    for (int i=0;i<MAX_ENEMIES;i++)
        if (!enemies[i].active) {
            Enemy& e=enemies[i]; memset(&e,0,sizeof(e));
            e.active=true; e.type=ETYPE_OCTOPUS;
            e.x=x; e.y=y; e.speedY=0.6f;
            e.hp=ENEMY_HP(ETYPE_OCTOPUS);
            e.shootTimer=60+(uint8_t)random(0,20);
            e.shootInterval=70;
            e.stepX=(x<SCR_W/2)?1.2f:-1.2f;
            return;
        }
}

// ============================================================
//  Бонусы
// ============================================================
static bool canDrop(uint8_t t) {
    if (t==PU_3WAY||t==PU_LASER||t==PU_CROSSED)
        return !fx.has3way && !fx.hasLaser && !fx.hasCrossed;
    if (t==PU_RAPID)  return !fx.hasRapid;
    if (t==PU_SHIELD) return !fx.hasShield;
    if (t==PU_BOMB)   return fx.bombs < MAX_BOMBS;
    return true;
}

static bool alreadyOnScreen(uint8_t t) {
    for (int i=0;i<MAX_POWERUPS;i++)
        if (powerups[i].active && powerups[i].type==t) return true;
    return false;
}

// ── Счётчики для гарантированных дропов ─────────────────────

static void tryDrop(float x, float y) {
    killsSinceAny++;
    if (!fx.has3way && !fx.hasLaser && !fx.hasCrossed) killsSinceWeapon++;

    // ── Гарантированный дроп оружия ──────────────────────────
    // Если прошло 12+ убийств без оружия И игрок без оружия → гарантия
    bool forceWeapon = (killsSinceWeapon >= 12);
    // Первое оружие всегда на убийстве 5-8 (начало уровня)
    if (!weaponDropped && killsSinceWeapon >= 5) forceWeapon = true;

    if (forceWeapon) {
        // Случайно выбираем одно из трёх оружий
        static const uint8_t weapons[] = {PU_3WAY, PU_LASER, PU_CROSSED};
        // Перемешиваем выбор чтобы не было предсказуемости
        uint8_t w = weapons[random(0, 3)];
        if (canDrop(w) && !alreadyOnScreen(w)) {
            spawn_powerup_at(x, y, w);
            killsSinceWeapon = 0;
            weaponDropped = true;
            return;
        }
    }

    // ── Гарантированный любой дроп каждые 6-8 убийств ────────
    bool forceDrop = (killsSinceAny >= 6 + random(0, 3));
    if (!forceDrop && random(0, 100) >= 22) return;  // 22% базовый шанс

    killsSinceAny = 0;

    // ── Взвешенный список кандидатов ─────────────────────────
    // Без оружия: шанс 35% что выпадет оружие
    // С оружием: только утилиты
    struct Candidate { uint8_t type; uint8_t weight; };
    Candidate pool[PU_COUNT];
    uint8_t n = 0;
    uint16_t totalW = 0;

    bool hasWeapon = fx.has3way || fx.hasLaser || fx.hasCrossed;

    for (uint8_t t=0; t<PU_COUNT; t++) {
        if (!canDrop(t)) continue;
        if (alreadyOnScreen(t)) continue;
        uint8_t w = 0;
        switch(t) {
            case PU_COIN:       w = 10; break;  // часто
            case PU_BONUS_PTS:  w = 6;  break;
            case PU_EXTRA_LIFE: w = 4;  break;
            case PU_SPEEDUP:    w = 5;  break;
            case PU_RAPID:      w = 6;  break;
            case PU_SHIELD:     w = 5;  break;
            case PU_BOMB:       w = 3;  break;  // редко
            // Оружие: только если нет активного оружия
            case PU_3WAY:
            case PU_LASER:
            case PU_CROSSED:    w = hasWeapon ? 0 : 8; break;
        }
        if (w > 0) { pool[n++] = {t, w}; totalW += w; }
    }
    if (n == 0 || totalW == 0) return;

    uint16_t roll = (uint16_t)random(0, totalW);
    uint16_t acc = 0;
    for (uint8_t i=0; i<n; i++) {
        acc += pool[i].weight;
        if (roll < acc) {
            spawn_powerup_at(x, y, pool[i].type);
            // Если выпало оружие — сбрасываем счётчик
            uint8_t t = pool[i].type;
            if (t==PU_3WAY||t==PU_LASER||t==PU_CROSSED) {
                killsSinceWeapon = 0;
                weaponDropped = true;
            }
            return;
        }
    }
}

static void applyPU(uint8_t t) {
    switch(t) {
        // Оружия взаимоисключающие
        case PU_3WAY:
            fx.hasLaser=false; fx.hasCrossed=false;
            fx.has3way=true; sirius_audio_play(SFX_EXTRA_LIFE); break;
        case PU_LASER:
            fx.has3way=false; fx.hasCrossed=false;
            fx.hasLaser=true; fx.laserCooldown=0; fx.laserTickCount=0;
            sirius_audio_play(SFX_BOMB); break;
        case PU_CROSSED:
            fx.has3way=false; fx.hasLaser=false;
            fx.hasCrossed=true; sirius_audio_play(SFX_EXTRA_LIFE); break;
        case PU_RAPID:   fx.hasRapid=true; sirius_audio_play(SFX_EXTRA_LIFE); break;
        case PU_SHIELD:  fx.hasShield=true; sirius_audio_play(SFX_EXTRA_LIFE); break;
        case PU_BOMB:
            if(fx.bombs<MAX_BOMBS){fx.bombs++;sirius_audio_play(SFX_EXTRA_LIFE);} break;
        case PU_BONUS_PTS: fx.timerBonusPts=PU_DURATION_BONUS_PTS; sirius_audio_play(SFX_EXTRA_LIFE); break;
        case PU_COIN:    player.score+=200; sirius_audio_play(SFX_ENEMY_HIT); break;
        case PU_EXTRA_LIFE:player.lives=min((int)player.lives+1,5); sirius_audio_play(SFX_EXTRA_LIFE); break;
        case PU_SPEEDUP: fx.timerSpeedup=PU_DURATION_SPEEDUP; sirius_audio_play(SFX_EXTRA_LIFE); break;
    }
}

// ============================================================
//  Попадание по врагу
// ============================================================
static void hit_enemy(int idx, uint8_t dmg) {
    Enemy& e=enemies[idx];
    e.hp-=dmg; e.hitFlash=HIT_FLASH_FRAMES;
    sirius_audio_play(SFX_ENEMY_HIT);
    if (e.hp<=0) {
        uint16_t pts=ENEMY_SCORE(e.type)*(fx.timerBonusPts>0?2:1);
        player.score+=pts;
        spawn_explosion(e.x+ENEMY_W(e.type)/2.0f,e.y+ENEMY_H(e.type)/2.0f,
                        e.type==ETYPE_OCTOPUS?2:1);
        sirius_audio_play(SFX_EXPLOSION);
        tryDrop(e.x+ENEMY_W(e.type)/2.0f-12,e.y);
        e.active=false;
    }
}

// ============================================================
//  Stinger: предвычисление статуса групп
// ============================================================
static uint8_t lastDiver[8];
static bool    grpHasDiver[8];
static uint8_t grpNextIdx[8];

static void stinger_precompute() {
    for (int g=0;g<8;g++) {
        grpHasDiver[g]=false;
        uint8_t ld=lastDiver[g], nextF=255, minF=255;
        for (int i=0;i<MAX_ENEMIES;i++) {
            Enemy& e=enemies[i];
            if (!e.active||e.type!=ETYPE_A_STINGER||(e.formGroup%8)!=g) continue;
            if (e.stingState==STING_DIVING||e.stingState==STING_RETURNING) grpHasDiver[g]=true;
            if (e.stingState==STING_HOLDING) {
                if (e.formIdx<minF) minF=e.formIdx;
                if (e.formIdx>ld&&e.formIdx<nextF) nextF=e.formIdx;
            }
        }
        grpNextIdx[g]=(nextF<255)?nextF:minF;
    }
}

// ============================================================
//  Движение врагов
// ============================================================
static void update_stinger(Enemy& e) {
    uint8_t g=e.formGroup%8;
    switch(e.stingState) {
        case STING_HOLDING:
            if (e.y<e.targetY){e.y+=e.speedY;if(e.y>=e.targetY)e.y=e.targetY;break;}
            e.angle+=0.04f;
            e.x=e.targetX+sinf(e.angle+e.formIdx)*4.0f;
            if (!grpHasDiver[g]) {
                if (e.holdTimer>0){e.holdTimer--;break;}
                if (e.formIdx==grpNextIdx[g]) {
                    e.stingState=STING_DIVING;
                    lastDiver[g]=e.formIdx;
                    e.holdTimer=45;
                    grpHasDiver[g]=true;
                }
            }
            break;
        case STING_DIVING:
            e.x+=constrain((player.x+PLAYER_W/2.0f-e.x)*0.04f,-2.0f,2.0f);
            e.y+=STINGER_DIVE_SPD;
            if (e.y>GAME_BOT-20) e.stingState=STING_RETURNING;
            if (e.y>GAME_BOT+10) { e.active=false; return; }
            break;
        case STING_RETURNING: {
            float dx=e.targetX-e.x, dy=e.targetY-e.y;
            float dist=sqrtf(dx*dx+dy*dy);
            if (dist<2.0f){e.x=e.targetX;e.y=e.targetY;e.stingState=STING_HOLDING;e.holdTimer=30;}
            else{e.x+=dx/dist*STINGER_RETURN_SPD;e.y+=dy/dist*STINGER_RETURN_SPD;}
            break;
        }
    }
}

static void update_strider(Enemy& e) {
    e.y+=e.speedY;
    e.x+=e.stepX;
    if (e.x<=5||e.x>=SCR_W-ENEMY_W(ETYPE_STRIDER)-5) e.stepX=-e.stepX;
    for (int i=0;i<MAX_ENEMIES;i++) {
        if (&enemies[i]==&e||!enemies[i].active||enemies[i].type!=ETYPE_STRIDER) continue;
        float dx=e.x-enemies[i].x, dy=e.y-enemies[i].y;
        float dist=sqrtf(dx*dx+dy*dy);
        float minD=(float)ENEMY_W(ETYPE_STRIDER)+2;
        if (dist>0&&dist<minD) e.x+=(dx/dist)*(minD-dist)*0.5f;
    }
    e.x=constrain(e.x,0.0f,(float)(SCR_W-ENEMY_W(ETYPE_STRIDER)));
}

static void update_octopus(Enemy& e) {
    e.y+=e.speedY;
    e.x+=e.stepX;
    if (e.x<=10||e.x>=SCR_W-ENEMY_W(ETYPE_OCTOPUS)-10) e.stepX=-e.stepX;
    e.x=constrain(e.x,0.0f,(float)(SCR_W-ENEMY_W(ETYPE_OCTOPUS)));
}

static void update_shoot(Enemy& e) {
    if (e.shootInterval==0||e.type==ETYPE_A_STINGER) return;
    if (e.shootTimer>0){e.shootTimer--;return;}
    e.shootTimer=e.shootInterval;
    float cx=e.x+ENEMY_W(e.type)/2.0f;
    float cy=e.y+ENEMY_H(e.type)-4;
    if (e.type==ETYPE_STRIDER) {
        enemy_bullet_fire(cx,cy,0,(float)E_BULLET_SPEED,1);
    } else if (e.type==ETYPE_OCTOPUS) {
        float tx=player.x+PLAYER_W/2.0f-cx, ty=(float)player.y-cy;
        float len=sqrtf(tx*tx+ty*ty);
        if (len>0.1f) enemy_bullet_fire(cx,cy,tx/len*ENERGY_BULLET_SPEED*0.4f,(float)ENERGY_BULLET_SPEED,2);
    }
}

// ============================================================
//  Стрельба игрока
// ============================================================
static void firePlayer() {
    float bx=player.x+PLAYER_W/2.0f-1;
    float by=(float)player.y;
    float spd=-(float)P_BULLET_SPEED;

    if (fx.hasCrossed) {
        // Crossed: один снаряд по центру
        fire_crossed(bx, by);
    } else if (fx.has3way) {
        // 3 пули с обычной скоростью
        fire_player_bullet(bx,    by, 0,    spd);
        fire_player_bullet(bx-7,  by+5, -2.0f, spd*0.9f);
        fire_player_bullet(bx+7,  by+5,  2.0f, spd*0.9f);
    } else {
        fire_player_bullet(bx, by, 0, spd);
    }
    // Чередуем вид пули
    fx.shotToggle = !fx.shotToggle;
    sirius_audio_play(SFX_SHOOT);
}

// ============================================================
//  Лазер — тикающий урон
// ============================================================
static void update_laser() {
    if (!fx.hasLaser) return;
    // Анимация кадра
    if (fx.laserAnimTimer>0) fx.laserAnimTimer--;
    else {
        fx.laserAnimTimer=3;
        fx.laserFrame=(fx.laserFrame+1)% 5;
    }
    if (fx.laserCooldown>0){fx.laserCooldown--;return;}
    if (fx.laserTickTimer>0){fx.laserTickTimer--;return;}
    fx.laserTickTimer=LASER_TICK_INTERVAL;
    float lx=player.x+PLAYER_W/2.0f-LASER_WIDTH/2.0f;
    uint8_t lh=(uint8_t)(player.y-GAME_TOP);
    for (int i=0;i<MAX_ENEMIES;i++) {
        if (!enemies[i].active) continue;
        if (aabb_hit(lx,(float)GAME_TOP,(uint8_t)LASER_WIDTH,lh,
                     enemies[i].x,enemies[i].y,ENEMY_W(enemies[i].type),ENEMY_H(enemies[i].type)))
            hit_enemy(i,1);
    }
    level1_check_laser(lx,(float)GAME_TOP,(uint8_t)LASER_WIDTH,lh);
    fx.laserTickCount++;
    if (fx.laserTickCount>=LASER_TICKS_PER_BURST){fx.laserTickCount=0;fx.laserCooldown=LASER_COOLDOWN;}
}

// ============================================================
//  Бомба SW3
// ============================================================
static void useBomb() {
    if (fx.bombs==0) return;
    fx.bombs--;
    sirius_audio_play(SFX_EXPLOSION);
    for (int i=0;i<MAX_ENEMIES;i++) {
        if (!enemies[i].active) continue;
        spawn_explosion(enemies[i].x+ENEMY_W(enemies[i].type)/2.0f,
                        enemies[i].y+ENEMY_H(enemies[i].type)/2.0f,
                        enemies[i].type==ETYPE_OCTOPUS?2:1);
        if (enemies[i].hp==1) {
            player.score+=ENEMY_SCORE(enemies[i].type)*(fx.timerBonusPts>0?2:1);
            enemies[i].active=false;
        } else {
            enemies[i].hp--;
            enemies[i].hitFlash=HIT_FLASH_FRAMES;
        }
    }
}

// ============================================================
//  Управление
// ============================================================
static void update_input() {
    int spd=PLAYER_SPEED*(nastyaMode?NASTYA_SPEED_MULT:1)*(fx.timerSpeedup>0?2:1);
    player.x+=joystick_axis_x()*spd;
    player.x=constrain(player.x,0.0f,(float)(SCR_W-PLAYER_W));

    bool firing=joystick_held(BTN_SW1)||joystick_held(BTN_SW2);

    // Автострельба при зажатой кнопке (не для лазера — лазер постоянный)
    if (firing && !fx.hasLaser) {
        uint8_t interval=fx.hasRapid?RAPID_FIRE_INTERVAL:AUTO_FIRE_INTERVAL;
        if (fx.autoFireTimer==0){firePlayer();fx.autoFireTimer=interval;}
        else fx.autoFireTimer--;
    } else if (!firing) {
        fx.autoFireTimer=0;
    }

    if (joystick_just_pressed(BTN_SW3)) useBomb();
    if (joystick_just_pressed(BTN_SW6)) {
        if (gameState==STATE_PLAYING) gameState=STATE_PAUSED;
        else if (gameState==STATE_PAUSED) gameState=STATE_PLAYING;
    }
}

// ============================================================
//  game_init
// ============================================================
void game_init() {
    memset(enemies,0,sizeof(enemies));
    memset(pBullets,0,sizeof(pBullets));
    memset(eBullets,0,sizeof(eBullets));
    memset(explosions,0,sizeof(explosions));
    memset(powerups,0,sizeof(powerups));
    memset(&fx,0,sizeof(fx));
    memset(lastDiver,255,sizeof(lastDiver));
    memset(grpHasDiver,0,sizeof(grpHasDiver));
    memset(grpNextIdx,0,sizeof(grpNextIdx));
    killsSinceWeapon=0; killsSinceAny=0; weaponDropped=false;

    player.x=(SCR_W-PLAYER_W)/2.0f;
    player.y=GAME_BOT-PLAYER_H-2;
    player.lives=PLAYER_LIVES;
    player.score=0;
    player.hiScore=sdcard_ready()?sdcard_load_hiscore():0;
    player.invTimer=0;
    nastyaMode=false; pauseSel=0; wantsMenu=false;

    for (int i=0;i<STAR_COUNT;i++) {
        stars[i].x=random(0,SCR_W); stars[i].y=random(GAME_TOP,GAME_BOT);
        stars[i].spd=(i%3==0)?2:1;
        uint8_t b=80+random(0,80);
        stars[i].col=fb.color565(b,b,b);
    }
    gameState=STATE_PLAYING; frameCount=0;
    level1_init();

    // Запускаем аудио-модуль (без этого вызова audioReady=false и звука нет)
    sirius_audio_init();
}

// Возвращает true когда игрок нажал SW5 на паузе — сигнал main.cpp вернуться в меню
bool game_wants_menu() {
    return wantsMenu;
}

static void update_explosions() {
    for (int i=0;i<MAX_EXPLOSIONS;i++) {
        if (!explosions[i].active) continue;
        if (explosions[i].timer>0){explosions[i].timer--;continue;}
        explosions[i].frame++; explosions[i].timer=2;
        if (explosions[i].frame>=6) explosions[i].active=false;
    }
}

// ============================================================
//  game_update
// ============================================================
void game_update() {
    if (gameState==STATE_PAUSED) {
        int nav=joystick_axis_y();
        static uint32_t lastNav=0;
        if (millis()-lastNav>200&&nav!=0){pauseSel=constrain(pauseSel+nav,0,2);lastNav=millis();}
        int adj=joystick_axis_x();
        static uint32_t lastAdj=0;
        if (millis()-lastAdj>100&&adj!=0){
            if(pauseSel==0)sirius_audio_set_volume(constrain(sirius_audio_get_volume()+adj*SETTINGS_STEP,0,255));
            else if(pauseSel==1)display_brightness(constrain(display_get_brightness()+adj*SETTINGS_STEP,0,255));
            lastAdj=millis();
        }
        if(joystick_just_pressed(BTN_SW1))nastyaMode=!nastyaMode;
        if(joystick_just_pressed(BTN_SW5)){ sirius_audio_release(); wantsMenu=true; return; }  // SW5 → главное меню
        if(joystick_just_pressed(BTN_SW6))gameState=STATE_PLAYING;
        update_explosions(); return;
    }
    if (gameState==STATE_PLAYER_DEAD) {
        frameCount++;
        if (frameCount%90==0) {
            player.x=(SCR_W-PLAYER_W)/2.0f; player.y=GAME_BOT-PLAYER_H-2;
            player.invTimer=PLAYER_INV_FRAMES; gameState=STATE_PLAYING;
        }
        update_explosions(); return;
    }
    if (gameState==STATE_GAME_OVER||gameState==STATE_STAGE_CLEAR) {
        if (joystick_just_pressed(BTN_SW6)) game_init();
        update_explosions(); return;
    }

    frameCount++;
    update_input();
    if (player.invTimer>0) player.invTimer--;
    if (fx.timerBonusPts>0) fx.timerBonusPts--;
    if (fx.timerSpeedup>0)  fx.timerSpeedup--;
    update_laser();

    level1_update(frameCount);
    level1_check_player_bullets();
    stinger_precompute();

    // Враги
    for (int i=0;i<MAX_ENEMIES;i++) {
        if (!enemies[i].active) continue;
        if (enemies[i].hitFlash>0) enemies[i].hitFlash--;
        switch(enemies[i].type) {
            case ETYPE_A_STINGER: update_stinger(enemies[i]); break;
            case ETYPE_STRIDER:   update_strider(enemies[i]); break;
            case ETYPE_OCTOPUS:   update_octopus(enemies[i]); break;
        }
        update_shoot(enemies[i]);
        if (enemies[i].y>GAME_BOT+10) enemies[i].active=false;
    }

    // Пули игрока
    for (int i=0;i<MAX_P_BULLETS;i++) {
        if (!pBullets[i].active) continue;
        pBullets[i].x+=pBullets[i].vx;
        pBullets[i].y+=pBullets[i].vy;
        // Анимация crossed
        if (pBullets[i].isCrossed) {
            pBullets[i].frame=(pBullets[i].frame+1)%CROSSED_FRAMES;
        }
        if (pBullets[i].y<GAME_TOP-10||pBullets[i].x<-5||pBullets[i].x>SCR_W+5)
            pBullets[i].active=false;
    }

    // Пули врагов
    for (int i=0;i<MAX_E_BULLETS;i++) {
        if (!eBullets[i].active) continue;
        eBullets[i].x+=eBullets[i].vx;
        eBullets[i].y+=eBullets[i].vy;
        if (eBullets[i].y>GAME_BOT+10||eBullets[i].y<GAME_TOP-10||
            eBullets[i].x<-10||eBullets[i].x>SCR_W+10)
            eBullets[i].active=false;
    }

    // Бонусы
    for (int i=0;i<MAX_POWERUPS;i++) {
        if (!powerups[i].active) continue;
        powerups[i].y+=POWERUP_SPEED;
        if (powerups[i].y>GAME_BOT+10) powerups[i].active=false;
    }

    // Коллизии: пули vs враги
    for (int b=0;b<MAX_P_BULLETS;b++) {
        if (!pBullets[b].active) continue;
        uint8_t bw = pBullets[b].isCrossed ? 16 : 2;
        uint8_t bh = pBullets[b].isCrossed ? 16 : 8;
        for (int e=0;e<MAX_ENEMIES;e++) {
            if (!enemies[e].active) continue;
            if (aabb_hit(pBullets[b].x,pBullets[b].y,bw,bh,
                         enemies[e].x,enemies[e].y,ENEMY_W(enemies[e].type),ENEMY_H(enemies[e].type))) {
                hit_enemy(e,1);
                if (!pBullets[b].isCrossed) pBullets[b].active=false;
                break;
            }
        }
    }

    // Коллизии: враги vs игрок
    if (player.invTimer==0&&!nastyaMode) {
        float px=player.x, py=(float)player.y;
        for (int i=0;i<MAX_E_BULLETS;i++) {
            if (!eBullets[i].active) continue;
            if (aabb_hit(eBullets[i].x,eBullets[i].y,4,6,px,py,PLAYER_W,PLAYER_H)) {
                eBullets[i].active=false; player_take_hit(); break;
            }
        }
        for (int i=0;i<MAX_ENEMIES;i++) {
            if (!enemies[i].active||enemies[i].type!=ETYPE_A_STINGER||
                enemies[i].stingState!=STING_DIVING) continue;
            if (aabb_hit(enemies[i].x,enemies[i].y,ENEMY_W(ETYPE_A_STINGER),ENEMY_H(ETYPE_A_STINGER),
                         px,py,PLAYER_W,PLAYER_H)) {
                spawn_explosion(enemies[i].x+12,enemies[i].y+12,0);
                enemies[i].active=false; player_take_hit(); break;
            }
        }
    }

    // Подбор бонусов
    for (int i=0;i<MAX_POWERUPS;i++) {
        if (!powerups[i].active) continue;
        if (aabb_hit(powerups[i].x,powerups[i].y,PU_W(powerups[i].type),PU_H(powerups[i].type),
                     player.x,(float)player.y,PLAYER_W,PLAYER_H)) {
            applyPU(powerups[i].type); powerups[i].active=false;
        }
    }

    // Звёзды
    for (int i=0;i<STAR_COUNT;i++) {
        stars[i].y+=stars[i].spd;
        if (stars[i].y>=GAME_BOT){stars[i].y=GAME_TOP;stars[i].x=random(0,SCR_W);}
    }
    update_explosions();
    
    // Звук — генерация семплов для I2S (вызывать каждый кадр)
    sirius_audio_update();
}

// ============================================================
//  game_draw
// ============================================================
void game_draw() {
    fb.fillSprite(COL_BLACK);
    for (int i=0;i<STAR_COUNT;i++) spr_star(stars[i].x,stars[i].y,stars[i].col);

    // Враги
    for (int i=0;i<MAX_ENEMIES;i++) {
        if (!enemies[i].active) continue;
        bool flash=(enemies[i].hitFlash>0&&(enemies[i].hitFlash%2==0));
        spr_enemy(enemies[i].type,(int)enemies[i].x,(int)enemies[i].y,frameCount,flash);
    }
    level1_draw_boss();

    // Бонусы
    for (int i=0;i<MAX_POWERUPS;i++) {
        if (!powerups[i].active) continue;
        if (powerups[i].y>GAME_BOT-35&&(frameCount/4)%2==0) continue;
        spr_powerup(powerups[i].type,(int)powerups[i].x,(int)powerups[i].y);
    }

    // Взрывы
    for (int i=0;i<MAX_EXPLOSIONS;i++) {
        if (!explosions[i].active) continue;
        spr_explosion(explosions[i].x,explosions[i].y,explosions[i].frame,explosions[i].size);
    }

    // Лазер (рисуем до игрока чтобы корабль был поверх)
    if (fx.hasLaser && fx.laserCooldown==0)
        spr_laser((int)player.x, player.y, fx.laserFrame);

    // Пули игрока
    for (int i=0;i<MAX_P_BULLETS;i++) {
        if (!pBullets[i].active) continue;
        if (pBullets[i].isCrossed)
            spr_crossed((int)pBullets[i].x-8,(int)pBullets[i].y-8, pBullets[i].frame);
        else
            spr_player_bullet((int)pBullets[i].x,(int)pBullets[i].y, fx.shotToggle);
    }

    // Пули врагов
    for (int i=0;i<MAX_E_BULLETS;i++) {
        if (!eBullets[i].active) continue;
        int bx=(int)eBullets[i].x, by=(int)eBullets[i].y;
        if (eBullets[i].type==2) {
            fb.fillCircle(bx,by,5,0x780F);
            fb.fillCircle(bx,by,3,0xF81F);
            fb.fillCircle(bx,by,1,0xFFFF);
        } else spr_enemy_bullet(bx,by);
    }

    // Игрок
    if (!(player.invTimer>0&&(frameCount/5)%2==0))
        spr_player((int)player.x,player.y,frameCount);

    // Щит
    if (fx.hasShield) {
        fb.drawCircle((int)(player.x+PLAYER_W/2),(int)(player.y+PLAYER_H/2),22,0x07FF);
        fb.drawCircle((int)(player.x+PLAYER_W/2),(int)(player.y+PLAYER_H/2),20,0x03EF);
    }

    // HUD
    fb.setTextSize(1);
    fb.setTextDatum(TL_DATUM); fb.setTextColor(COL_WHITE);
    fb.drawNumber(player.score,4,4);
    fb.setTextDatum(TR_DATUM); fb.setTextColor(COL_GOLD);
    fb.drawNumber(player.hiScore,SCR_W-4,4);
    for (int i=0;i<player.lives;i++) spr_life_icon(4+i*12,GAME_BOT+4);
    for (int b=0;b<fx.bombs;b++) {
        fb.fillCircle(6+b*10,GAME_BOT+14,4,0xFD20);
        fb.fillCircle(6+b*10,GAME_BOT+14,2,0xFF00);
    }
    // Иконки активных бонусов
    int ix=SCR_W-14;
    auto ico=[&](bool c,uint16_t col){ if(c){fb.fillRect(ix,GAME_BOT+4,10,10,col);ix-=12;} };
    ico(fx.has3way,   0xFD20);
    ico(fx.hasLaser,  0x07FF);
    ico(fx.hasCrossed,0xF81F);
    ico(fx.hasRapid,  0x07E0);
    ico(fx.hasShield, 0xFFFF);
    ico(fx.timerBonusPts>0,0xF800);
    ico(fx.timerSpeedup>0, 0xFFE0);
    if (nastyaMode){fb.setTextDatum(MC_DATUM);fb.setTextColor(COL_GREEN);fb.drawString("NASTYA",SCR_W/2,10);}

    // Оверлеи
    if (gameState==STATE_PAUSED) {
        fb.fillRect(20,SCR_H/2-70,SCR_W-40,140,0x1082);
        fb.setTextDatum(MC_DATUM);fb.setTextColor(COL_WHITE);fb.setTextSize(1);
        fb.drawString("PAUSE",SCR_W/2,SCR_H/2-55);
        const char* lbl[]={"VOLUME","BRIGHTNESS","NASTYA MODE"};
        int y0=SCR_H/2-28;
        for (int i=0;i<3;i++) {
            fb.setTextColor(i==pauseSel?COL_YELLOW:COL_WHITE);
            fb.setTextDatum(TL_DATUM);fb.drawString(lbl[i],28,y0+i*26);
            fb.setTextDatum(TR_DATUM);
            if(i==0)fb.drawNumber(sirius_audio_get_volume(),SCR_W-28,y0+i*26);
            else if(i==1)fb.drawNumber(display_get_brightness(),SCR_W-28,y0+i*26);
            else{fb.setTextColor(nastyaMode?COL_GREEN:COL_LTGRAY);fb.drawString(nastyaMode?"ON":"OFF",SCR_W-28,y0+i*26);}
        }
        fb.setTextColor(COL_LTGRAY);fb.setTextDatum(MC_DATUM);
        fb.drawString("SW1=NASTYA SW5=MENU SW6=GO",SCR_W/2,SCR_H/2+58);
    }
    if (gameState==STATE_GAME_OVER) {
        fb.setTextDatum(MC_DATUM);fb.setTextColor(COL_RED);fb.setTextSize(2);
        fb.drawString("GAME OVER",SCR_W/2,SCR_H/2-20);
        fb.setTextSize(1);fb.setTextColor(COL_WHITE);
        fb.drawNumber(player.score,SCR_W/2,SCR_H/2+10);
        fb.setTextColor(COL_LTGRAY);fb.drawString("SW6 - RESTART",SCR_W/2,SCR_H/2+35);
    }
    if (gameState==STATE_STAGE_CLEAR) {
        fb.setTextDatum(MC_DATUM);fb.setTextColor(COL_GOLD);fb.setTextSize(2);
        fb.drawString("STAGE 1",SCR_W/2,SCR_H/2-30);fb.drawString("CLEAR",SCR_W/2,SCR_H/2);
        fb.setTextSize(1);fb.setTextColor(COL_WHITE);
        fb.drawNumber(player.score,SCR_W/2,SCR_H/2+30);
        fb.setTextColor(COL_LTGRAY);fb.drawString("SW6 - RESTART",SCR_W/2,SCR_H/2+50);
    }
}