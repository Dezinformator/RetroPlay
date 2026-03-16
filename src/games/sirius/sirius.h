#pragma once
#include <Arduino.h>

// ============================================================
//  sirius.h — вся игровая логика SIRIUS
// ============================================================

// Состояния игры
enum GameState {
    STATE_SPLASH,       // заставка / титульный экран
    STATE_PLAYING,      // активная игра
    STATE_PAUSED,       // пауза (SW2)
    STATE_PLAYER_DEAD,  // анимация смерти + пауза перед возрождением
    STATE_STAGE_CLEAR,  // уровень пройден
    STATE_GAME_OVER     // конец игры
};

void game_init();    // вызвать один раз в setup()
void game_update();  // вызвать каждый кадр
void game_draw();    // вызвать каждый кадр после game_update()
