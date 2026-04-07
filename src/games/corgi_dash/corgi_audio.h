#pragma once

// ============================================================
//  corgi_audio.h — звуковые эффекты игры CORGI DASH
//  ESP32 генерирует синтезированные тоны через аппаратный I2S.
//  Всё асинхронно — игровой цикл не блокируется.
// ============================================================

enum CorgiSoundEffect {
    CORGI_SFX_JUMP,          // прыжок
    CORGI_SFX_COLLECT,       // подбор кости
    CORGI_SFX_HIT,           // столкновение с препятствием
    CORGI_SFX_GAME_OVER,     // конец игры
    CORGI_SFX_LEVEL_UP       // новый уровень
};

void corgi_audio_init();
void corgi_audio_play(CorgiSoundEffect sfx);
void corgi_audio_update();

// Регулировка громкости (использует общий модуль audio.h)
void corgi_audio_set_volume(int v);
int  corgi_audio_get_volume();
