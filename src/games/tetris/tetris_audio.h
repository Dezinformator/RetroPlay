#pragma once

// ============================================================
//  tetris_audio.h — звуковые эффекты игры TETRIS
//  ESP32 генерирует синтезированные тоны через аппаратный I2S.
//  Всё асинхронно — игровой цикл не блокируется.
// ============================================================

enum TetrisSoundEffect {
    TETRIS_SFX_MOVE,         // движение фигуры
    TETRIS_SFX_ROTATE,       // поворот фигуры
    TETRIS_SFX_DROP,         // падение фигуры
    TETRIS_SFX_LINE_CLEAR,   // удаление линии
    TETRIS_SFX_TETRIS,       // 4 линии одновременно
    TETRIS_SFX_LEVEL_UP,     // новый уровень
    TETRIS_SFX_GAME_OVER     // конец игры
};

void tetris_audio_init();
void tetris_audio_play(TetrisSoundEffect sfx);
void tetris_audio_update();

// Регулировка громкости (использует общий модуль audio.h)
void tetris_audio_set_volume(int v);
int  tetris_audio_get_volume();
