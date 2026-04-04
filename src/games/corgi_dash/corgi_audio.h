#pragma once
#include <Arduino.h>

// ============================================================
//  corgi_audio.h — звуковая система для CORGI DASH
//  MAX98357 I2S аудио усилитель
// ============================================================

// Инициализация звуковой системы (уже сделано в audio.h/audio.cpp)
// Используем существующую систему из проекта

// Типы звуков для игры
enum CorgiSound {
    SND_COLLECT_BONE,      // сбор косточки
    SND_COLLECT_TOY,       // сбор игрушки
    SND_COLLECT_FOOD,      // сбор еды
    SND_SPEEDUP,           // ускорение
    SND_HIT,               // урон
    SND_JUMP,              // прыжок
    SND_GAME_OVER          // конец игры
};

// Воспроизведение звука
void corgi_play_sound(CorgiSound sound);
