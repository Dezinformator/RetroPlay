#include <Arduino.h>
#include <driver/i2s.h>
#include "audio.h"
#include "config.h"

// ============================================================
//  audio.cpp — синтез звука через I2S + MAX98357
// ============================================================

#define I2S_PORT         I2S_NUM_0
#define AUDIO_CHUNK_SAMPLES  256
#define MAX_SEGMENTS          6

int masterVolume = 180;   // теперь глобальная переменная

void audio_set_volume(int v) {
    masterVolume = constrain(v, 0, 255);
}

int audio_get_volume() {
    return masterVolume;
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

static const SfxDef SFX_TABLE[] = {
    { 2, {{880, 25, WAVE_SQUARE,   200}, {440, 20, WAVE_SWEEP_DN, 140}} },
    { 3, {{220, 30,  WAVE_NOISE,   160}, {660, 60,  WAVE_SWEEP_UP,220}, {330, 40, WAVE_SWEEP_DN,180}} },
    { 2, {{600, 20, WAVE_SQUARE,   180}, {300, 25, WAVE_SWEEP_DN, 120}} },
    { 3, {{150, 40,  WAVE_NOISE,  220}, {100, 60,  WAVE_SQUARE, 200}, {0, 20, WAVE_SQUARE, 0}} },
    { 4, {{80,  50,  WAVE_NOISE,   255}, {120, 80,  WAVE_NOISE,   200}, {60,  70,  WAVE_SWEEP_DN,160}, {40,  60,  WAVE_NOISE,   100}} },
    { 4, {{523, 80,  WAVE_SINE, 180}, {659, 80,  WAVE_SINE, 180}, {784, 80,  WAVE_SINE, 200}, {1047,120, WAVE_SINE, 220}} },
    { 3, {{440, 60,  WAVE_SINE, 160}, {660, 60,  WAVE_SINE, 180}, {880, 80,  WAVE_SINE, 200}} },
    { 3, {{200, 40,  WAVE_SWEEP_UP, 180}, {800, 80,  WAVE_SQUARE,   200}, {400, 50,  WAVE_SWEEP_DN, 140}} },
    { 2, {{330, 60, WAVE_SINE, 140}, {220, 60, WAVE_SINE, 100}} },
};

static bool     audioReady    = false;
static int8_t   currSeg       = -1;
static uint8_t  currSfxIdx    = 0;
static uint32_t segSamplesLeft = 0;
static float    phase          = 0.0f;
static float    sweepFreq      = 0.0f;

static const uint8_t SFX_PRIORITY[] = {1,2,1,4,5,3,3,2,2};
static uint8_t currPriority = 0;

void audio_init() {
    i2s_config_t cfg = {
        .mode                 = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate          = I2S_SAMPLE_RATE,
        .bits_per_sample      = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format       = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags     = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count        = 4,
        .dma_buf_len          = AUDIO_CHUNK_SAMPLES,
        .use_apll             = false,
        .tx_desc_auto_clear   = true,
    };
    i2s_pin_config_t pins = {
        .bck_io_num   = I2S_BCLK,
        .ws_io_num    = I2S_LRCLK,
        .data_out_num = I2S_DIN,
        .data_in_num  = I2S_PIN_NO_CHANGE,
    };
    esp_err_t err = i2s_driver_install(I2S_PORT, &cfg, 0, NULL);
    if (err != ESP_OK) {
        Serial.printf("[AUDIO] i2s_driver_install error: %d\n", err);
        return;
    }
    i2s_set_pin(I2S_PORT, &pins);
    i2s_zero_dma_buffer(I2S_PORT);
    audioReady = true;
    Serial.println("[AUDIO] I2S OK (MAX98357)");
}

void audio_play(SoundEffect sfx) {
    if (!audioReady) return;
    uint8_t idx = (uint8_t)sfx;
    if (idx >= sizeof(SFX_TABLE) / sizeof(SfxDef)) return;
    if (currSeg >= 0 && SFX_PRIORITY[idx] < currPriority) return;

    currSfxIdx    = idx;
    currSeg       = 0;
    currPriority  = SFX_PRIORITY[idx];
    phase         = 0.0f;

    const SfxSegment& seg = SFX_TABLE[idx].segs[0];
    segSamplesLeft = (uint32_t)seg.durationMs * I2S_SAMPLE_RATE / 1000;
    sweepFreq      = (float)seg.freqHz;
}

static int16_t synthSample(const SfxSegment& seg) {
    if (seg.freqHz == 0) return 0;
    float freq = seg.freqHz;
    int16_t raw = 0;

    if (seg.wave == WAVE_SWEEP_DN || seg.wave == WAVE_SWEEP_UP) freq = sweepFreq;
    float phaseInc = freq / (float)I2S_SAMPLE_RATE;

    switch (seg.wave) {
        case WAVE_SQUARE: raw = (phase < 0.5f) ? 8000 : -8000; break;
        case WAVE_SINE:   raw = (int16_t)(sinf(phase * 2.0f * 3.14159f) * 8000.0f); break;
        case WAVE_NOISE:  raw = (int16_t)((random(65536) - 32768) >> 2); break;
        case WAVE_SWEEP_DN:
            raw = (phase < 0.5f) ? 8000 : -8000;
            sweepFreq *= 0.9998f; if (sweepFreq < 40.0f) sweepFreq = 40.0f;
            phaseInc = sweepFreq / (float)I2S_SAMPLE_RATE;
            break;
        case WAVE_SWEEP_UP:
            raw = (phase < 0.5f) ? 8000 : -8000;
            sweepFreq *= 1.0002f; if (sweepFreq > 4000.0f) sweepFreq = 4000.0f;
            phaseInc = sweepFreq / (float)I2S_SAMPLE_RATE;
            break;
    }

    phase += phaseInc;
    if (phase >= 1.0f) phase -= 1.0f;

    return (int16_t)((int32_t)raw * seg.volume / 255 * masterVolume / 255);
}

void audio_update() {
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
            segSamplesLeft = (uint32_t)ns.durationMs * I2S_SAMPLE_RATE / 1000;
            sweepFreq = (float)ns.freqHz;
        }

        const SfxSegment& seg = sfx.segs[currSeg];
        int16_t s = synthSample(seg);
        buf[i*2]   = s;
        buf[i*2+1] = s;
        segSamplesLeft--;
        i++;
    }

    size_t bytesWritten = 0;
    i2s_write(I2S_PORT, buf, sizeof(buf), &bytesWritten, 0);
}