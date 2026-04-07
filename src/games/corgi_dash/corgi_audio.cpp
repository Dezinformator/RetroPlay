#include <Arduino.h>
#include <driver/i2s.h>
#include "corgi_audio.h"
#include "audio.h"  // общие функции I2S

// ============================================================
//  corgi_audio.cpp — синтез звука для игры CORGI DASH
//  Использует общий модуль audio.cpp для работы с I2S
// ============================================================

#define I2S_PORT         I2S_NUM_0
#define AUDIO_CHUNK_SAMPLES  256
#define MAX_SEGMENTS          4

// Функции громкости используют общий модуль
void corgi_audio_set_volume(int v) {
    audio_set_master_volume(v);
}

int corgi_audio_get_volume() {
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

// Таблица звуков для Corgi Dash
static const SfxDef SFX_TABLE[] = {
    // CORGI_SFX_JUMP - быстрый высокий тон вверх
    { 2, {{600, 40, WAVE_SQUARE, 200}, {800, 30, WAVE_SQUARE, 160}} },
    
    // CORGI_SFX_COLLECT - позитивный "динь"
    { 3, {{880, 30, WAVE_SINE, 180}, {1100, 40, WAVE_SINE, 200}, {1320, 50, WAVE_SINE, 160}} },
    
    // CORGI_SFX_HIT - резкий короткий звук
    { 2, {{200, 50, WAVE_NOISE, 255}, {100, 60, WAVE_NOISE, 180}} },
    
    // CORGI_SFX_GAME_OVER - падающая волна
    { 4, {{440, 80, WAVE_SINE, 200}, {330, 80, WAVE_SINE, 180}, {220, 100, WAVE_SINE, 160}, {110, 120, WAVE_SINE, 100}} },
    
    // CORGI_SFX_LEVEL_UP - восходящий арпеджио
    { 4, {{523, 60, WAVE_SINE, 160}, {659, 60, WAVE_SINE, 180}, {784, 60, WAVE_SINE, 200}, {1047, 80, WAVE_SINE, 220}} },
};

static bool     audioReady    = false;
static int8_t   currSeg       = -1;
static uint8_t  currSfxIdx    = 0;
static uint32_t segSamplesLeft = 0;
static float    phase          = 0.0f;
static float    sweepFreq      = 0.0f;

static const uint8_t SFX_PRIORITY[] = {1, 2, 3, 4, 3};  // приоритеты звуков
static uint8_t currPriority = 0;

void corgi_audio_init() {
    // I2S драйвер уже инициализирован в main.cpp через audio_init_i2s()
    // Здесь только сброс состояния звуковой системы игры
    audioReady    = true;
    currSeg       = -1;
    currPriority  = 0;
    Serial.println("[CORGI_AUDIO] Готов к работе");
}

void corgi_audio_play(CorgiSoundEffect sfx) {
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

void corgi_audio_update() {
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
