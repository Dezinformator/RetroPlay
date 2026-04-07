#pragma once

// ============================================================
//  sirius_audio.h — звуковые эффекты + музыка для SIRIUS
// ============================================================

enum SoundEffect {
    SFX_SHOOT,        // обычный выстрел
    SFX_CHARGE_FIRE,  // заряженный выстрел
    SFX_ENEMY_HIT,    // попадание во врага
    SFX_PLAYER_HIT,   // попадание в игрока
    SFX_EXPLOSION,    // взрыв
    SFX_STAGE_CLEAR,  // уровень пройден
    SFX_EXTRA_LIFE,   // щит/бонус активирован
    SFX_BOMB,         // лазер/бомба
    SFX_SHIELD_END    // щит истекает
};

// Инициализация (синтез звуков + запуск музыки)
void sirius_audio_init();

// Воспроизведение звукового эффекта
void sirius_audio_play(SoundEffect sfx);

// Генерация аудио (вызывается каждый кадр в game_update)
void sirius_audio_update();

// Остановка музыки при выходе из игры
void sirius_audio_release();

// Регулировка громкости (0-255)
void sirius_audio_set_volume(int v);
int  sirius_audio_get_volume();