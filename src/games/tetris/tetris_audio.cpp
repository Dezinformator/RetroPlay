#include <Arduino.h>
#include <driver/i2s.h>
#include "tetris_audio.h"
#include "audio.h"  // общие функции I2S

// ============================================================
//  tetris_audio.cpp — синтез звука для игры TETRIS
//  Использует общий модуль audio.cpp для работы с I2S
//  Звуки в стиле классического Game Boy Tetris
// ============================================================

#define I2S_PORT         I2S_NUM_0
#define AUDIO_CHUNK_SAMPLES  256
#define MAX_SEGMENTS          6

// Функции громкости используют общий модуль
void tetris_audio_set_volume(int v) {
    audio_set_master_volume(v);
}

int tetris_audio_get_volume() {
    return audio_get_master_volume();
}

// Формы волны
enum WaveForm {
    WAVE_SQUARE, WAVE_SINE, WAVE_NOISE, WAVE_SWEEP_DN, WAVE_SWEEP_UP
};

struct SfxSegment {
    uint16_t freqHz;
    uint16_t durationMs;
    WaveForm wave;
    uint8_t  volume;
};

struct SfxDef {
    uint8_t    segCount;
    SfxSegment segs[MAX_SEGMENTS];
};

// Таблица звуков для Tetris (в стиле Game Boy)
static const SfxDef SFX_TABLE[] = {
    // TETRIS_SFX_MOVE - короткий клик при движении
    { 1, {{1200, 30, WAVE_SQUARE, 120}} },
    
    // TETRIS_SFX_ROTATE - быстрый высокий тон
    { 1, {{1600, 40, WAVE_SQUARE, 150}} },
    
    // TETRIS_SFX_DROP - падающий тон
    { 2, {{800, 50, WAVE_SQUARE, 180}, {400, 60, WAVE_SWEEP_DN, 160}} },
    
    // TETRIS_SFX_LINE_CLEAR - восходящая арпеджио
    { 4, {{659, 50, WAVE_SQUARE, 160}, {784, 50, WAVE_SQUARE, 180}, {988, 50, WAVE_SQUARE, 200}, {1319, 80, WAVE_SQUARE, 220}} },
    
    // TETRIS_SFX_TETRIS - праздничная арпеджио (4 линии)
    { 6, {{523, 40, WAVE_SQUARE, 180}, {659, 40, WAVE_SQUARE, 200}, {784, 40, WAVE_SQUARE, 220}, 
          {1047, 50, WAVE_SQUARE, 240}, {1319, 50, WAVE_SQUARE, 240}, {1568, 100, WAVE_SQUARE, 255}} },
    
    // TETRIS_SFX_LEVEL_UP - торжественный фанфар
    { 5, {{523, 60, WAVE_SINE, 180}, {659, 60, WAVE_SINE, 200}, {784, 60, WAVE_SINE, 220}, 
          {1047, 80, WAVE_SINE, 240}, {1319, 120, WAVE_SINE, 255}} },
    
    // TETRIS_SFX_GAME_OVER - нисходящая грустная мелодия
    { 5, {{880, 100, WAVE_SINE, 200}, {784, 100, WAVE_SINE, 180}, {659, 100, WAVE_SINE, 160}, 
          {523, 120, WAVE_SINE, 140}, {440, 150, WAVE_SINE, 100}} },
};

static bool     audioReady    = false;
static int8_t   currSeg       = -1;
static uint8_t  currSfxIdx    = 0;
static uint32_t segSamplesLeft = 0;
static float    phase          = 0.0f;
static float    sweepFreq      = 0.0f;

static const uint8_t SFX_PRIORITY[] = {1, 1, 2, 3, 5, 4, 6};  // приоритеты звуков
static uint8_t currPriority = 0;

void tetris_audio_init() {
    // I2S драйвер уже инициализирован в main.cpp через audio_init_i2s()
    // Здесь только сброс состояния звуковой системы игры
    audioReady    = true;
    currSeg       = -1;
    currPriority  = 0;
    Serial.println("[TETRIS_AUDIO] Готов к работе");
}

void tetris_audio_play(TetrisSoundEffect sfx) {
    if (!audioReady) return;
    uint8_t idx = (uint8_t)sfx;
    if (idx >= sizeof(SFX_TABLE) / sizeof(SfxDef)) return;
    if (currSeg >= 0 && SFX_PRIORITY[idx] < currPriority) return;

    currSfxIdx    = idx;
    currSeg       = 0;
    currPriority  = SFX_PRIORITY[idx];
    phase         = 0.0f;

    const SfxSegment& seg = SFX_TABLE[idx].segs[0];
    segSamplesLeft = (uint32_t)seg.durationMs * 22050 / 1000;  // I2S_SAMPLE_RATE
    sweepFreq      = (float)seg.freqHz;
}

static int16_t synthSample(const SfxSegment& seg) {
    if (seg.freqHz == 0) return 0;
    float freq = seg.freqHz;
    int16_t raw = 0;

    if (seg.wave == WAVE_SWEEP_DN || seg.wave == WAVE_SWEEP_UP) freq = sweepFreq;
    float phaseInc = freq / 22050.0f;  // I2S_SAMPLE_RATE

    switch (seg.wave) {
        case WAVE_SQUARE: raw = (phase < 0.5f) ? 8000 : -8000; break;
        case WAVE_SINE:   raw = (int16_t)(sinf(phase * 2.0f * 3.14159f) * 8000.0f); break;
        case WAVE_NOISE:  raw = (int16_t)((random(65536) - 32768) >> 2); break;
        case WAVE_SWEEP_DN:
            raw = (phase < 0.5f) ? 8000 : -8000;
            sweepFreq *= 0.9998f; if (sweepFreq < 40.0f) sweepFreq = 40.0f;
            phaseInc = sweepFreq / 22050.0f;
            break;
        case WAVE_SWEEP_UP:
            raw = (phase < 0.5f) ? 8000 : -8000;
            sweepFreq *= 1.0002f; if (sweepFreq > 4000.0f) sweepFreq = 4000.0f;
            phaseInc = sweepFreq / 22050.0f;
            break;
    }

    phase += phaseInc;
    if (phase >= 1.0f) phase -= 1.0f;

    int masterVol = audio_get_master_volume();
    return (int16_t)((int32_t)raw * seg.volume / 255 * masterVol / 255);
}

void tetris_audio_update() {
    if (!audioReady || currSeg < 0) return;

    const SfxDef& sfx = SFX_TABLE[currSfxIdx];
    static int16_t buf[AUDIO_CHUNK_SAMPLES * 2];
    int i = 0;

    while (i < AUDIO_CHUNK_SAMPLES) {
        if (segSamplesLeft == 0) {
            currSeg++;
            if (currSeg >= sfx.segCount) {
                while (i < AUDIO_CHUNK_SAMPLES) { buf[i*2] = 0; buf[i*2+1] = 0; i++; }
                currSeg = -1; currPriority = 0; break;
            }
            phase = 0.0f;
            const SfxSegment& ns = sfx.segs[currSeg];
            segSamplesLeft = (uint32_t)ns.durationMs * 22050 / 1000;
            sweepFreq = (float)ns.freqHz;
        }

        const SfxSegment& seg = sfx.segs[currSeg];
        int16_t s = synthSample(seg);
        buf[i*2]   = s;
        buf[i*2+1] = s;
        segSamplesLeft--;
        i++;
    }

    audio_write_samples(buf, AUDIO_CHUNK_SAMPLES * 2);
}
