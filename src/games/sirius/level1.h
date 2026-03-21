#pragma once
#include <Arduino.h>

// ============================================================
//  level1.h — данные и логика уровня 1
//
//  Содержит: скрипт волн, логику босса, коллизии игрока с боссом.
//  sirius.cpp вызывает эти функции каждый кадр.
// ============================================================

void level1_init();

// Основной апдейт: волны + апдейт босса
void level1_update(int frameCount);

// Вызывается из sirius.cpp для проверки пуль игрока с боссом
void level1_check_player_bullets();

// Вызывается из sirius.cpp для проверки заряженного снаряда с боссом
void level1_check_charge(float cx, float cy, uint8_t radius, uint8_t damage);

// Вызывается из sirius.cpp для проверки лазера игрока с боссом
void level1_check_laser(float lx, float ly, uint8_t lw, uint8_t lh);

// Рисует спрайт(ы) босса — вызывается из game_draw()
void level1_draw_boss();
