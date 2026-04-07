#include <Arduino.h>
#include <driver/i2s.h>
#include <SD.h>
#include "sirius_audio.h"
#include "sirius_config.h"

// ============================================================
//  sirius_audio.cpp — синтез звука + музыка для SIRIUS
//
//  ВАЖНО: I2S драйвер уже запущен общим модулем audio.cpp!
//  Этот модуль только генерирует звук, НЕ инициализирует драйвер.
// ============================================================

#define I2S_PORT         I2S_NUM_0
#define I2S_SAMPLE_RATE  22050
#define AUDIO_CHUNK_SAMPLES  256
#define MAX_SEGMENTS          6

// ═══════════════════════════════════════════════════════════
//  ГРОМКОСТЬ
// ═══════════════════════════════════════════════════════════

static int masterVolume = 200;

void sirius_audio_set_volume(int v) {
    masterVolume = constrain(v, 0, 255);
}

int sirius_audio_get_volume() {
    return masterVolume;
}

// ═══════════════════════════════════════════════════════════
//  СИНТЕЗ ЗВУКОВ
// ═══════════════════════════════════════════════════════════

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
    { 2, {{880, 25, WAVE_SQUARE,   200}, {440, 20, WAVE_SWEEP_DN, 140}} },  // SFX_SHOOT
    { 3, {{220, 30,  WAVE_NOISE,   160}, {660, 60,  WAVE_SWEEP_UP,220}, {330, 40, WAVE_SWEEP_DN,180}} },  // SFX_CHARGE_FIRE
    { 2, {{600, 20, WAVE_SQUARE,   180}, {300, 25, WAVE_SWEEP_DN, 120}} },  // SFX_ENEMY_HIT
    { 3, {{150, 40,  WAVE_NOISE,  220}, {100, 60,  WAVE_SQUARE, 200}, {0, 20, WAVE_SQUARE, 0}} },  // SFX_PLAYER_HIT
    { 4, {{80,  50,  WAVE_NOISE,   255}, {120, 80,  WAVE_NOISE,   200}, {60,  70,  WAVE_SWEEP_DN,160}, {40,  60,  WAVE_NOISE,   100}} },  // SFX_EXPLOSION
    { 4, {{523, 80,  WAVE_SINE, 180}, {659, 80,  WAVE_SINE, 180}, {784, 80,  WAVE_SINE, 200}, {1047,120, WAVE_SINE, 220}} },  // SFX_STAGE_CLEAR
    { 3, {{440, 60,  WAVE_SINE, 160}, {660, 60,  WAVE_SINE, 180}, {880, 80,  WAVE_SINE, 200}} },  // SFX_EXTRA_LIFE
    { 3, {{200, 40,  WAVE_SWEEP_UP, 180}, {800, 80,  WAVE_SQUARE,   200}, {400, 50,  WAVE_SWEEP_DN, 140}} },  // SFX_BOMB
    { 2, {{330, 60, WAVE_SINE, 140}, {220, 60, WAVE_SINE, 100}} },  // SFX_SHIELD_END
};

static const uint8_t SFX_PRIORITY[] = {1,2,1,4,5,3,3,2,2};

static bool     audioReady    = false;
static int8_t   currSeg       = -1;
static uint8_t  currSfxIdx    = 0;
static uint32_t segSamplesLeft = 0;
static float    phase          = 0.0f;
static float    sweepFreq      = 0.0f;
static uint8_t  currPriority   = 0;

// ═══════════════════════════════════════════════════════════
//  ФОНОВАЯ МУЗЫКА
// ═══════════════════════════════════════════════════════════

static File musicFile;
static bool musicPlaying = false;
static bool musicLoop = false;
static float musicVolume = 0.25;  // 25%
static int16_t musicBuffer[256];
static int musicBufferPos = 0;
static int musicBufferSize = 0;

// ═══════════════════════════════════════════════════════════
//  ИНИЦИАЛИЗАЦИЯ (БЕЗ ЗАПУСКА I2S — драйвер уже работает!)
// ═══════════════════════════════════════════════════════════

void sirius_audio_init() {
    audioReady = true;
    currSeg = -1;
    currPriority = 0;
    
    // Запускаем музыку
    if (!SD.begin()) {
        Serial.println("[SIRIUS_AUDIO] SD не готова");
    } else if (!SD.exists("/sirius_music.wav")) {
        Serial.println("[SIRIUS_AUDIO] sirius_music.wav не найден");
    } else {
        musicFile = SD.open("/sirius_music.wav", FILE_READ);
        if (musicFile && musicFile.size() >= 44) {
            musicFile.seek(44);  // пропускаем WAV заголовок
            musicPlaying = true;
            musicLoop = true;
            musicBufferPos = 0;
            musicBufferSize = 0;
            Serial.println("[SIRIUS_AUDIO] Музыка запущена");
        } else {
            Serial.println("[SIRIUS_AUDIO] Ошибка файла музыки");
        }
    }
    
    Serial.println("[SIRIUS_AUDIO] Готов к работе (используется общий I2S драйвер)");
}

// ═══════════════════════════════════════════════════════════
//  ВОСПРОИЗВЕДЕНИЕ ЗВУКА
// ═══════════════════════════════════════════════════════════

void sirius_audio_play(SoundEffect sfx) {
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

// ═══════════════════════════════════════════════════════════
//  СИНТЕЗ СЕМПЛА
// ═══════════════════════════════════════════════════════════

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
            sweepFreq *= 0.9998f;
            if (sweepFreq < 40.0f) sweepFreq = 40.0f;
            phaseInc = sweepFreq / (float)I2S_SAMPLE_RATE;
            break;
        case WAVE_SWEEP_UP:
            raw = (phase < 0.5f) ? 8000 : -8000;
            sweepFreq *= 1.0002f;
            if (sweepFreq > 4000.0f) sweepFreq = 4000.0f;
            phaseInc = sweepFreq / (float)I2S_SAMPLE_RATE;
            break;
    }

    phase += phaseInc;
    if (phase >= 1.0f) phase -= 1.0f;

    return (int16_t)((int32_t)raw * seg.volume / 255 * masterVolume / 255);
}

// ═══════════════════════════════════════════════════════════
//  ГЕНЕРАЦИЯ АУДИО (вызывается каждый кадр)
// ═══════════════════════════════════════════════════════════

void sirius_audio_update() {
    if (!audioReady) return;

    // ═══ ГЕНЕРАЦИЯ SFX (синтез) ═══
    int32_t sfx_sample = 0;
    
    if (currSeg >= 0) {
        const SfxDef& sfx = SFX_TABLE[currSfxIdx];
        
        if (segSamplesLeft == 0) {
            currSeg++;
            if (currSeg >= sfx.segCount) {
                currSeg = -1;
                currPriority = 0;
            } else {
                phase = 0.0f;
                const SfxSegment& ns = sfx.segs[currSeg];
                segSamplesLeft = (uint32_t)ns.durationMs * I2S_SAMPLE_RATE / 1000;
                sweepFreq = (float)ns.freqHz;
            }
        }
        
        if (currSeg >= 0) {
            const SfxSegment& seg = sfx.segs[currSeg];
            sfx_sample = synthSample(seg);
            segSamplesLeft--;
        }
    }
    
    // ═══ ЧТЕНИЕ МУЗЫКИ ═══
    int32_t music_sample = 0;
    
    if (musicPlaying && musicFile) {
        // Если буфер пуст, читаем новый блок
        if (musicBufferPos >= musicBufferSize) {
            musicBufferSize = musicFile.read(
                (uint8_t*)musicBuffer,
                sizeof(musicBuffer)
            ) / 2;
            
            musicBufferPos = 0;
            
            // Если файл закончился
            if (musicBufferSize == 0) {
                if (musicLoop) {
                    // Начинаем заново
                    musicFile.seek(44);
                    musicBufferSize = musicFile.read(
                        (uint8_t*)musicBuffer,
                        sizeof(musicBuffer)
                    ) / 2;
                } else {
                    sirius_audio_release();
                }
            }
        }
        
        // Читаем семпл
        if (musicBufferPos < musicBufferSize) {
            int16_t raw = musicBuffer[musicBufferPos++];
            music_sample = (int32_t)(raw * musicVolume);
        }
    }
    
    // ═══ МИКШЕР: SFX + МУЗЫКА ═══
    int32_t mixed = sfx_sample + music_sample;
    
    // Защита от клиппинга
    if (mixed > 32767) {
        mixed = 32767;
    } else if (mixed < -32768) {
        mixed = -32768;
    }
    
    // ═══ ОТПРАВКА В I2S ═══
    int16_t output = (int16_t)mixed;
    int16_t stereo[2] = {output, output};
    size_t bytes_written;
    i2s_write(I2S_NUM_0, stereo, sizeof(stereo), &bytes_written, portMAX_DELAY);
}

// ═══════════════════════════════════════════════════════════
//  ОСТАНОВКА МУЗЫКИ
// ═══════════════════════════════════════════════════════════

void sirius_audio_release() {
    if (musicFile) {
        musicFile.close();
    }
    musicPlaying = false;
    musicBufferPos = 0;
    musicBufferSize = 0;
    audioReady = false;
    Serial.println("[SIRIUS_AUDIO] Музыка остановлена");
}
