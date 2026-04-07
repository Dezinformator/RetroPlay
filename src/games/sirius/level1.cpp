#include "level1.h"
#include "sirius.h"
#include "sprites.h"
#include "display.h"
#include "sirius_config.h"
#include "sirius_audio.h"
#include <math.h>

// ============================================================
//  level1.cpp — скрипт уровня 1
//
//  3 типа врагов: a_stinger, strider, octopus
//  Без босса (убран до лучших времён)
//
//  Структура (~2800 кадров, ~93 сек):
//
//  Акт 1 (кадры  60- 700): знакомство
//    — a-stinger группы по 3
//    — strider одиночки и пары
//
//  Акт 2 (кадры 800-1600): усложнение
//    — a-stinger группы по 4-5
//    — strider группы по 3
//    — миксы strider + stinger
//
//  Акт 3 (кадры 1700-2400): финал
//    — плотные волны stinger + strider
//    — 2 octopus как мини-босс
//
//  Принципы баланса:
//    — MAX_ENEMIES=10, но одновременно на экране не более 5-6
//    — Между волнами пауза 80-120 кадров (2.5-4 сек)
//    — Strider стреляет редко (shootInterval=120)
//    — Stinger не стреляет вообще
//    — Только 2 octopus и только в конце
// ============================================================

static bool _complete   = false;
static bool _bossActive = false;  // зарезервировано для будущего

// ── Вспомогательные: подсчёт активных врагов ─────────────────
static int activeEnemyCount() {
    int n=0;
    for(int i=0;i<MAX_ENEMIES;i++) if(enemies[i].active) n++;
    return n;
}

// ── Спавн групп ───────────────────────────────────────────────

// Группа стингеров: count штук, равномерно распределены
static void spawnStingers(uint8_t count, uint8_t groupId, float centerX) {
    float xs[5];
    float spacing = (float)STINGER_SPACING;
    float startX  = centerX - (count-1)*spacing/2.0f;
    for(int i=0;i<count;i++)
        xs[i] = constrain(startX + i*spacing, 12.0f, (float)(SCR_W - 12 - 24));
    enemy_spawn_stinger_group(xs, count, groupId);
}

// Группа strider: count штук, летят вниз с зигзагом
static void spawnStriders(uint8_t count, float startX, float spacing, float speed=1.2f) {
    for(int i=0;i<count;i++) {
        float x = startX + i*spacing;
        x = constrain(x, 10.0f, (float)(SCR_W-34));
        // Чередуем направление зигзага
        enemy_spawn_strider(x, -25.0f - i*20.0f, speed, 120);
    }
}

// ============================================================
//  Публичные функции
// ============================================================
void level1_init() {
    _complete   = false;
    _bossActive = false;
}

void level1_update(int fc) {
    if(_complete) return;

    // ═══ АКТ 1: ЗНАКОМСТВО ═══════════════════════════════════

    // Волна 1.1 — первые 3 стингера, медленно
    if(fc==80)  spawnStingers(3, 1, SCR_W/2.0f);

    // Волна 1.2 — одиночный strider слева
    if(fc==180 && activeEnemyCount()<=2)
        spawnStriders(1, 30, 0);

    // Волна 1.3 — одиночный strider справа
    if(fc==260 && activeEnemyCount()<=2)
        spawnStriders(1, SCR_W-54, 0);

    // Волна 1.4 — стингеры снова, другой центр
    if(fc==360 && activeEnemyCount()<=1)
        spawnStingers(3, 2, 60);

    // Волна 1.5 — пара strider
    if(fc==460 && activeEnemyCount()<=2)
        spawnStriders(2, 40, 60, 1.0f);

    // Волна 1.6 — стингеры справа
    if(fc==560 && activeEnemyCount()<=1)
        spawnStingers(3, 3, SCR_W-60.0f);

    // Волна 1.7 — одиночный strider через центр
    if(fc==660 && activeEnemyCount()<=2)
        spawnStriders(1, SCR_W/2.0f-12, 0, 1.2f);

    // ═══ АКТ 2: УСЛОЖНЕНИЕ ════════════════════════════════════

    // Волна 2.1 — 4 стингера
    if(fc==800 && activeEnemyCount()<=1)
        spawnStingers(4, 4, SCR_W/2.0f);

    // Волна 2.2 — 3 strider
    if(fc==930 && activeEnemyCount()<=2)
        spawnStriders(3, 25, 52, 1.1f);

    // Волна 2.3 — стингеры + strider одновременно
    if(fc==1060 && activeEnemyCount()<=1) {
        spawnStingers(3, 5, 50);
        spawnStriders(1, SCR_W-50, 0, 1.0f);
    }

    // Волна 2.4 — 5 стингеров (максимум на этом уровне)
    if(fc==1200 && activeEnemyCount()<=1)
        spawnStingers(5, 6, SCR_W/2.0f);

    // Волна 2.5 — 3 strider с разных сторон
    if(fc==1330 && activeEnemyCount()<=3)
        spawnStriders(3, 15, 65, 1.2f);

    // Волна 2.6 — стингеры + 2 strider
    if(fc==1460 && activeEnemyCount()<=1) {
        spawnStingers(4, 7, 80);
        spawnStriders(2, SCR_W-90, 45, 1.1f);
    }

    // ═══ АКТ 3: ФИНАЛ ════════════════════════════════════════

    // Волна 3.1 — 4 стингера + 2 strider
    if(fc==1620 && activeEnemyCount()<=1) {
        spawnStingers(4, 8, SCR_W/2.0f);
        spawnStriders(2, 20, 110, 1.3f);
    }

    // Волна 3.2 — 3 strider плотно
    if(fc==1760 && activeEnemyCount()<=3)
        spawnStriders(3, 30, 50, 1.4f);

    // Волна 3.3 — финальные 5 стингеров
    if(fc==1890 && activeEnemyCount()<=2)
        spawnStingers(5, 9, SCR_W/2.0f);

    // Волна 3.4 — 3 strider пока стингеры зависают
    if(fc==2020 && activeEnemyCount()<=5)
        spawnStriders(3, 15, 65, 1.3f);

    // ═══ МИНИ-БОСС: 2 OCTOPUS ════════════════════════════════

    // Появляются когда поле почти очищено
    if(fc==2200 && activeEnemyCount()<=1) {
        enemy_spawn_octopus(30, -(float)ENEMY_H(ETYPE_OCTOPUS)-10);
        enemy_spawn_octopus(SCR_W-62, -(float)ENEMY_H(ETYPE_OCTOPUS)-10);
    }

    // Конец уровня — через 400 кадров после появления octopus
    // (или когда оба убиты — проверяем отдельно)
    if(fc==2600 && activeEnemyCount()==0) {
        _complete = true;
        level_complete();
    }
    // Страховка: если octopus убиты раньше
    if(fc>2250 && activeEnemyCount()==0 && !_complete) {
        // Небольшая пауза и финиш
        static int clearTimer=0;
        clearTimer++;
        if(clearTimer>60) { _complete=true; level_complete(); }
    }
}

// ── Коллизии пуль игрока с боссом (заглушка, нет босса) ─────
void level1_check_player_bullets() {}

// ── Коллизия лазера с боссом (заглушка) ──────────────────────
void level1_check_laser(float lx,float ly,uint8_t lw,uint8_t lh) {}

// ── Отрисовка босса (заглушка) ────────────────────────────────
void level1_draw_boss() {}
