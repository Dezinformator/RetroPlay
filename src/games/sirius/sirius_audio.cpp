#include <Arduino.h>
#include <driver/i2s.h>
#include "sirius_audio.h"
#include "sirius_config.h"
#include "config.h"   // TARGET_FPS

// ============================================================
//  sirius_audio.cpp — только SFX синтез, музыки нет.
//
//  Генерация блоком SAMPLES_PER_FRAME (735) семплов за кадр.
//  Никаких обращений к SD — никаких рывков.
// ============================================================

#define I2S_PORT          I2S_NUM_0
#define I2S_SAMPLE_RATE   22050
#define SAMPLES_PER_FRAME (I2S_SAMPLE_RATE / TARGET_FPS)   // 735 при 30 FPS
#define MAX_SEGMENTS      6
#define SFX_AMPLITUDE     8000   // амплитуда сырого сигнала

// ═══════════════════════════════════════════════════════════
//  МАСТЕР-ГРОМКОСТЬ
// ═══════════════════════════════════════════════════════════

static int masterVolume = 200;

void sirius_audio_set_volume(int v) { masterVolume = constrain(v, 0, 255); }
int  sirius_audio_get_volume()      { return masterVolume; }

// ═══════════════════════════════════════════════════════════
//  ОПИСАНИЕ SFX
// ═══════════════════════════════════════════════════════════

enum WaveForm {
    WAVE_SQUARE,
    WAVE_SINE,
    WAVE_NOISE,
    WAVE_SWEEP_DN,
    WAVE_SWEEP_UP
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

static const SfxDef SFX_TABLE[] = {

    // SFX_SHOOT
    { 2, {
        {1100, 14, WAVE_SQUARE,   200},
        {320,  20, WAVE_SWEEP_DN, 100}
    }},

    // SFX_CHARGE_FIRE
    { 4, {
        {150,  18, WAVE_NOISE,    150},
        {650,  30, WAVE_SWEEP_UP, 180},
        {1600, 40, WAVE_SQUARE,   220},
        {300,  35, WAVE_SWEEP_DN, 120}
    }},

    // SFX_ENEMY_HIT
    { 2, {
        {850,  11, WAVE_SQUARE,   170},
        {160,  16, WAVE_SWEEP_DN,  95}
    }},

    // SFX_PLAYER_HIT
    { 4, {
        {95,   28, WAVE_NOISE,    230},
        {70,   45, WAVE_SQUARE,   200},
        {50,   38, WAVE_SWEEP_DN, 165},
        {30,   30, WAVE_NOISE,     90}
    }},

    // SFX_EXPLOSION
    { 4, {
        {100,  30, WAVE_NOISE,    240},
        {75,   80, WAVE_NOISE,    200},
        {50,   65, WAVE_SWEEP_DN, 150},
        {30,   50, WAVE_NOISE,     80}
    }},

    // SFX_STAGE_CLEAR
    { 5, {
        {523,  70, WAVE_SINE, 180},
        {659,  70, WAVE_SINE, 190},
        {784,  70, WAVE_SINE, 200},
        {1047, 85, WAVE_SINE, 215},
        {1319,110, WAVE_SINE, 230}
    }},

    // SFX_EXTRA_LIFE
    { 3, {
        {660,  40, WAVE_SINE, 165},
        {880,  40, WAVE_SINE, 180},
        {1320, 70, WAVE_SINE, 205}
    }},

    // SFX_BOMB
    { 4, {
        {65,   30, WAVE_NOISE,    190},
        {260,  50, WAVE_SWEEP_UP, 205},
        {1000, 65, WAVE_SQUARE,   225},
        {450,  45, WAVE_SWEEP_DN, 135}
    }},

    // SFX_SHIELD_END
    { 3, {
        {880,  38, WAVE_SINE,     150},
        {440,  45, WAVE_SINE,     115},
        {220,  58, WAVE_SWEEP_DN,  80}
    }},
};

// Приоритеты (5 = высший)
static const uint8_t SFX_PRIORITY[] = {
    1,  // SHOOT
    2,  // CHARGE_FIRE
    1,  // ENEMY_HIT
    5,  // PLAYER_HIT
    4,  // EXPLOSION
    3,  // STAGE_CLEAR
    3,  // EXTRA_LIFE
    2,  // BOMB
    2   // SHIELD_END
};

// ═══════════════════════════════════════════════════════════
//  СОСТОЯНИЕ СИНТЕЗАТОРА
// ═══════════════════════════════════════════════════════════

static bool     audioReady     = false;
static int8_t   currSeg        = -1;
static uint8_t  currSfxIdx     = 0;
static uint32_t segSamplesLeft = 0;
static float    phase          = 0.0f;
static float    sweepFreq      = 0.0f;
static uint8_t  currPriority   = 0;

// Стерео выходной буфер: 735 * 2 * 2 байта = 2940 байт
static int16_t outBuf[SAMPLES_PER_FRAME * 2];

// ═══════════════════════════════════════════════════════════
//  ИНИЦИАЛИЗАЦИЯ — вызывать из game_init()!
// ═══════════════════════════════════════════════════════════

void sirius_audio_init() {
    audioReady   = true;
    currSeg      = -1;
    currPriority = 0;
    phase        = 0.0f;
    Serial.println("[SIRIUS_AUDIO] Готов (только SFX)");
}

// ═══════════════════════════════════════════════════════════
//  ЗАПУСК SFX
// ═══════════════════════════════════════════════════════════

void sirius_audio_play(SoundEffect sfx) {
    if (!audioReady) return;

    uint8_t idx = (uint8_t)sfx;
    if (idx >= sizeof(SFX_TABLE) / sizeof(SfxDef)) return;

    // Звук с меньшим приоритетом не перебивает текущий
    if (currSeg >= 0 && SFX_PRIORITY[idx] < currPriority) return;

    currSfxIdx     = idx;
    currSeg        = 0;
    currPriority   = SFX_PRIORITY[idx];
    phase          = 0.0f;

    const SfxSegment& s = SFX_TABLE[idx].segs[0];
    segSamplesLeft = (uint32_t)s.durationMs * I2S_SAMPLE_RATE / 1000;
    sweepFreq      = (float)s.freqHz;
}

// ═══════════════════════════════════════════════════════════
//  СИНТЕЗ ОДНОГО СЕМПЛА
// ═══════════════════════════════════════════════════════════

static int16_t synthSample(const SfxSegment& seg) {
    if (seg.freqHz == 0 || seg.volume == 0) return 0;

    float freq = (seg.wave == WAVE_SWEEP_DN || seg.wave == WAVE_SWEEP_UP)
                  ? sweepFreq : (float)seg.freqHz;
    int32_t raw = 0;

    switch (seg.wave) {
        case WAVE_SQUARE:
            raw = (phase < 0.5f) ? SFX_AMPLITUDE : -SFX_AMPLITUDE;
            break;
        case WAVE_SINE:
            raw = (int32_t)(sinf(phase * 2.0f * 3.14159265f) * SFX_AMPLITUDE);
            break;
        case WAVE_NOISE:
            raw = (int32_t)((random(65536) - 32768) * SFX_AMPLITUDE / 32768);
            break;
        case WAVE_SWEEP_DN:
            raw = (phase < 0.5f) ? SFX_AMPLITUDE : -SFX_AMPLITUDE;
            sweepFreq *= 0.9997f;
            if (sweepFreq < 30.0f) sweepFreq = 30.0f;
            freq = sweepFreq;
            break;
        case WAVE_SWEEP_UP:
            raw = (phase < 0.5f) ? SFX_AMPLITUDE : -SFX_AMPLITUDE;
            sweepFreq *= 1.0003f;
            if (sweepFreq > 5000.0f) sweepFreq = 5000.0f;
            freq = sweepFreq;
            break;
    }

    phase += freq / (float)I2S_SAMPLE_RATE;
    if (phase >= 1.0f) phase -= 1.0f;

    return (int16_t)(raw * seg.volume / 255 * masterVolume / 255);
}

// ═══════════════════════════════════════════════════════════
//  ГЕНЕРАЦИЯ АУДИО — один вызов за кадр в конце game_update()
// ═══════════════════════════════════════════════════════════

void sirius_audio_update() {
    if (!audioReady) return;

    for (int i = 0; i < SAMPLES_PER_FRAME; i++) {

        int32_t sample = 0;

        if (currSeg >= 0) {
            // Переключаем сегмент когда текущий закончился
            while (currSeg >= 0 && segSamplesLeft == 0) {
                const SfxDef& sfx = SFX_TABLE[currSfxIdx];
                currSeg++;
                if (currSeg >= (int8_t)sfx.segCount) {
                    currSeg      = -1;
                    currPriority = 0;
                    break;
                }
                phase          = 0.0f;
                const SfxSegment& ns = sfx.segs[currSeg];
                segSamplesLeft = (uint32_t)ns.durationMs * I2S_SAMPLE_RATE / 1000;
                sweepFreq      = (float)ns.freqHz;
            }

            if (currSeg >= 0) {
                sample = synthSample(SFX_TABLE[currSfxIdx].segs[currSeg]);
                segSamplesLeft--;
            }
        }

        // Применяем мастер-громкость
        sample = (sample * masterVolume) / 255;
        if      (sample >  32767) sample =  32767;
        else if (sample < -32768) sample = -32768;

        int16_t out       = (int16_t)sample;
        outBuf[i * 2]     = out;
        outBuf[i * 2 + 1] = out;
    }

    size_t bytes_written;
    i2s_write(I2S_PORT, outBuf, sizeof(outBuf), &bytes_written, pdMS_TO_TICKS(50));
}

// ═══════════════════════════════════════════════════════════
//  ОСТАНОВКА
// ═══════════════════════════════════════════════════════════

void sirius_audio_release() {
    audioReady   = false;
    currSeg      = -1;
    currPriority = 0;
    Serial.println("[SIRIUS_AUDIO] Остановлен");
}
