#pragma once

// ============================================================
//  audio.h — звуковые эффекты через MAX98357 (I2S)
//  ESP32 генерирует синтезированные тоны через аппаратный I2S.
//  Всё асинхронно — игровой цикл не блокируется.
// ============================================================

enum SoundEffect {
    SFX_SHOOT,        // обычный выстрел
    SFX_CHARGE_FIRE,  // заряженный выстрел
    SFX_ENEMY_HIT,    // попадание во врага
    SFX_PLAYER_HIT,   // попадание в игрока
    SFX_EXPLOSION,    // взрыв (смерть игрока / game over)
    SFX_STAGE_CLEAR,  // уровень пройден
    SFX_EXTRA_LIFE,   // щит активирован
    SFX_BOMB,         // лазер
    SFX_SHIELD_END    // щит истекает
};

void audio_init();
void audio_play(SoundEffect sfx);
void audio_update();

// Регулировка громкости (0-255)
void audio_set_volume(int v);
int  audio_get_volume();   // ← добавлено для синхронизации с меню паузы